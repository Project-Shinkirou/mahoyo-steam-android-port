# Local integration notes

Upstream david419kr/mahoyo-steam-android-port at efbf9a3f7fa74abbc8e47c686d0397bcd49fe368 (MIT). Initial validation used v0.6.16 (7d7ec7c).
The standalone build links the original woh_runtime and mahoyo_vm sources without editing them. The producer translates Steam files to their input layout, uses the original shaders from SceneRenderer and NoiseSpecial, and maps snapshots to CoreKit OpenGL ES, media and input. Android app code remains upstream. Platform data mappings follow SteamMetadata and SteamResources. CoreKit SDK dc28addb5802cf48f99a1b5345bc10c70a90a5bb is GPL-3.0-only for the Rust SDK. nlohmann/json 3.11.3 is MIT. Windows test bundles use locally installed Android Emulator ANGLE and D3D components. Local testing only. Do not distribute these bundles. No original game content included.

The read-only Android candidate links the unchanged upstream VM and runtime
archives, the ShinkiEMU C++ adapter and mahoyo-media in one Cargo cdylib.
The bridge exports the CoreKit query and uses Resources/ for the fallback
fonts. The producer reports the original MIT license and these notes.
This CI path neither allocates a fork release identity nor creates a public ZIP.
