//! Thin binding to CoreKit codecs. The C++ core owns each handle on a single
//! session thread. Decoded buffers are never freed on the other side of the ABI.
use kira::sound::static_sound::StaticSoundData;
use std::{panic::catch_unwind, ptr, sync::atomic::AtomicBool};
struct Track {
    sound: StaticSoundData,
    pos: f64,
    region: Option<(usize, usize)>,
}
#[unsafe(no_mangle)]
unsafe extern "C" fn mahoyo_sound(
    data: *const u8,
    n: usize,
    repeat: bool,
    start: u32,
    end: u32,
) -> *mut Track {
    catch_unwind(|| {
        if data.is_null() || n == 0 || n > 128 * 1024 * 1024 {
            return ptr::null_mut();
        }
        let input = unsafe { std::slice::from_raw_parts(data, n) };
        let Ok(sound) = shinki_emu_sdk::decode_audio(input, 24_000_000, &AtomicBool::new(false))
        else {
            return ptr::null_mut();
        };
        let len = sound.frames.len();
        let region = repeat.then(|| {
            if start < end && end as usize <= len {
                (start as usize, end as usize)
            } else {
                (0, len)
            }
        });
        Box::into_raw(Box::new(Track {
            sound,
            pos: 0.,
            region,
        }))
    })
    .unwrap_or(ptr::null_mut())
}
#[unsafe(no_mangle)]
unsafe extern "C" fn mahoyo_mix(
    track: *mut Track,
    out: *mut f32,
    frames: usize,
    volume: f32,
    pan: f32,
) -> bool {
    if track.is_null() || out.is_null() || frames > 48000 {
        return false;
    }
    let t = unsafe { &mut *track };
    let output = unsafe { std::slice::from_raw_parts_mut(out, frames * 2) };
    let samples = &t.sound.frames;
    let step = f64::from(t.sound.sample_rate) / 48000.;
    for pair in output.chunks_exact_mut(2) {
        if let Some((a, b)) = t.region {
            if t.pos >= b as f64 {
                t.pos = a as f64 + (t.pos - b as f64) % (b - a) as f64;
            }
        }
        let Some(f) = samples.get(t.pos as usize) else {
            return false;
        };
        pair[0] += f.left * volume * (2. - pan / 64.).clamp(0., 1.);
        pair[1] += f.right * volume * (pan / 64.).clamp(0., 1.);
        t.pos += step;
    }
    true
}
#[unsafe(no_mangle)]
unsafe extern "C" fn mahoyo_drop_sound(p: *mut Track) {
    if !p.is_null() {
        drop(unsafe { Box::from_raw(p) });
    }
}

#[cfg(windows)]
mod movie {
    use super::*;
    use shinki_emu_sdk::video::*;
    use std::{
        fs::File,
        time::{Duration, Instant},
    };
    use std::{
        os::windows::ffi::OsStrExt,
        sync::{Arc, OnceLock},
    };
    pub struct Video {
        staged: Arc<OnceLock<Vec<u16>>>,
        worker: VideoDecoderWorker,
        current: Option<DecodedMediaPacket>,
        generation: Option<u64>,
    }
    fn wait(worker: &mut VideoDecoderWorker) -> Option<DecodeCompletion> {
        let start = Instant::now();
        while start.elapsed() < Duration::from_secs(90) {
            if let Some(event) = worker.poll().ok()? {
                return Some(event);
            }
            std::thread::sleep(Duration::from_millis(1));
        }
        None
    }
    #[unsafe(no_mangle)]
    unsafe extern "C" fn mahoyo_video(
        file: *const std::ffi::c_char,
        off: u64,
        len: u64,
        duration: *mut u64,
    ) -> *mut Video {
        catch_unwind(|| -> Option<*mut Video> {
            let path = unsafe { std::ffi::CStr::from_ptr(file) }.to_str().ok()?;
            let mut f = File::open(path).ok()?;
            let range = off..off.checked_add(len)?;
            let limits = VideoLimits {
                max_encoded_bytes: 384 * 1024 * 1024,
                ..Default::default()
            };
            let staged = Arc::new(OnceLock::new());
            let keep = staged.clone();
            let mut worker = VideoDecoderWorker::open_preferred_file(
                move |stop| {
                    let file = stage_movie_range(&mut f, range, None, limits, stop)?;
                    let _ = keep.set(
                        file.path()
                            .as_os_str()
                            .encode_wide()
                            .chain(std::iter::once(0))
                            .collect(),
                    );
                    Ok(file)
                },
                None,
                limits,
                None,
            )
            .ok()?;
            let DecodeCompletion::Opened(cfg) = wait(&mut worker)? else {
                return None;
            };
            if !cfg.has_video {
                return None;
            }
            unsafe {
                *duration = cfg.duration_us / 1000;
            }
            Some(Box::into_raw(Box::new(Video {
                staged,
                worker,
                current: None,
                generation: None,
            })))
        })
        .ok()
        .flatten()
        .unwrap_or(ptr::null_mut())
    }
    #[unsafe(no_mangle)]
    unsafe extern "C" fn mahoyo_video_path(v: *const Video) -> *const u16 {
        unsafe { &*v }
            .staged
            .get()
            .map_or(ptr::null(), |p| p.as_ptr())
    }
    #[unsafe(no_mangle)]
    unsafe extern "C" fn mahoyo_video_next(v: *mut Video, view: *mut BgraView<'static>) -> i32 {
        let v = unsafe { &mut *v };
        if v.worker.request_next(1, 32 * 1024 * 1024).is_err() {
            return -1;
        }
        let Some(DecodeCompletion::Packets { mut packets, eof }) = wait(&mut v.worker) else {
            return -1;
        };
        v.current = packets.pop();
        let Some(p) = &v.current else {
            return if eof { 0 } else { -1 };
        };
        let DecodedMediaPacket::Video { packet, .. } = p else {
            return -1;
        };
        let expected = *v.generation.get_or_insert(packet.generation);
        let Some(data) = BgraView::from_packet(p, expected) else {
            return -1;
        };
        // Borrowed until next/seek/drop. No Rust reference escapes into C++.
        unsafe {
            std::ptr::copy_nonoverlapping(
                (&raw const data).cast::<u8>(),
                view.cast::<u8>(),
                std::mem::size_of_val(&data),
            );
        }
        1
    }
    #[unsafe(no_mangle)]
    unsafe extern "C" fn mahoyo_drop_video(v: *mut Video) {
        if !v.is_null() {
            drop(unsafe { Box::from_raw(v) });
        }
    }
}

// Only called on a native CCIT miss. The source buffer remains owned by the
// caller for this synchronous rasterization. Results are cached by GLES.
#[unsafe(no_mangle)]
unsafe extern "C" fn mahoyo_glyph(bytes: *const u8, len: usize, code: u32, rgba: *mut u8) -> i32 {
    use swash::{
        FontRef,
        scale::{Render, ScaleContext, Source},
    };
    if bytes.is_null() || len == 0 || len > 64 * 1024 * 1024 {
        return -1;
    }
    catch_unwind(|| {
        let data = unsafe { std::slice::from_raw_parts(bytes, len) };
        let Some(font) = FontRef::from_index(data, 0) else {
            return -1;
        };
        if rgba.is_null() {
            return 1;
        }
        let Some(ch) = char::from_u32(code) else {
            return 0;
        };
        let gid = font.charmap().map(ch);
        if gid == 0 {
            return 0;
        }
        let mut ctx = ScaleContext::new();
        let mut scaler = ctx.builder(font).size(64.).build();
        let Some(image) = Render::new(&[Source::Outline]).render(&mut scaler, gid) else {
            return 0;
        };
        let p = image.placement;
        let pixels = unsafe { std::slice::from_raw_parts_mut(rgba, 64 * 64 * 4) };
        pixels.fill(0);
        for y in 0..p.height as i32 {
            for x in 0..p.width as i32 {
                let (dx, dy) = (x + p.left, 54 + y - p.top);
                if (0..64).contains(&dx) && (0..64).contains(&dy) {
                    let k = (dy * 64 + dx) as usize * 4;
                    let alpha = image.data[(y * p.width as i32 + x) as usize];
                    pixels[k..k + 4].copy_from_slice(&[255, 255, 255, alpha]);
                }
            }
        }
        1
    })
    .unwrap_or(-1)
}
