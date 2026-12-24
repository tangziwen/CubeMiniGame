![](logo.png)
![](Doc/Images/screen.png)
===================
### What's This?

<b>Cube Engine</b> is my own hobby project, It's a small Graphic Engine written in c++ and powered by ~~OpenGL~~ and Vulkan, I develop it so that I can improve my knowledges of CG and common programming Skills(generic algorithm, code style, design patterns).

CubeEngine now is integrated with new script language tina.

### Asset search paths

Keep shaders, shared material definitions
(`.matdef`) and gameplay configuration in `CubeMiniGame/Asset`. The game also
needs a separate copy of the art, audio, models and fonts. A fresh clone does
not include those files.

```text
MyProject/
    CubeMiniGame/
        EngineConfig.json
        Asset/                       # HLSL, MatLibs, JSON
    CubeMiniGameAssets/
        Asset/                       # Models, Texture, Audio, Blocks, UITexture, ...
            Fonts/                   # NotoSansCJK-Medium.ttc, NotoSans-Medium.ttf
```

The client looks for [EngineConfig.json](EngineConfig.json) beside its executable
and then in each parent directory. The nearest file must identify the engine
with `"Engine": "CubeEngine"`. A missing or invalid configuration stops startup.
Pass `--root-dir "D:/Games/CubeMiniGame"` to select a specific directory instead.
The process working directory stays unchanged.

The Windows build copies the DLLs listed in [RuntimeDlls.txt](cmake/RuntimeDlls.txt)
beside the executables. It gets the SPIR-V enabled `dxcompiler.dll` from the
pinned DXC release and the remaining DLLs from `CubeEngine/libVC`. For offline
builds, set `CUBEENGINE_DXC_DIR` to an extracted DXC release directory.

Shader sources live in `Asset/HLSL/`. Run `HlslTests.exe Asset/HLSL` from the
project root to check compilation and reflection. Add `--gpu` to compare the
instanced geometry transform and uniform values with a Vulkan compute readback.

For RenderDoc, enable `Debug.ShaderDebugInfo` in `EngineConfig.json` and restart
the client. This embeds HLSL source, line mappings and debug names in the Vulkan
shaders. Set `Debug.DisableShaderOptimization` as well for easier stepping and
variable inspection. Both options default to false. Shipping resets both to false.
Shader debugging is independent of validation layers. It requires the device
extension `VK_KHR_shader_non_semantic_info` with the current Vulkan 1.0 target.

Launch `CubeClient.exe` from RenderDoc and set the capture path to a directory
writable by the client, such as `LocalCaptures/` under the project root.
Select a draw and use Debug Pixel in Texture Viewer or Debug Vertex in Mesh
Viewer. For a dispatch, select the compute stage and debug a thread.
The capture contains the HLSL version compiled at capture time.

The client checks `Asset.SearchPaths` from top to bottom. The first matching
relative filename wins. Each entry names a directory (`discrete`) or an archive
(`package`). Relative paths start at the directory containing `EngineConfig.json`. Include `./` explicitly
to search it. A missing package is logged and skipped. Keep a model, its
`.matList` and its textures together.

To move the assets, close the client, move the whole `CubeMiniGameAssets` folder
and update its `Asset/` path in `EngineConfig.json`. For development on drive D,
the following `Asset` group gives loose files priority over the base package.

```json
{
    "SearchPaths": [
        { "Path": "./Asset/", "Type": "discrete" },
        { "Path": "D:/CubeMiniGameAssets/Asset/", "Type": "discrete" },
        { "Path": "./", "Type": "discrete" },
        { "Path": "./asset.pkg", "Type": "package" }
    ]
}
```

For a release, the same list can put a downloaded patch ahead of loose
overrides and the base package. Restart the client after changing the list.

```json
{
    "SearchPaths": [
        { "Path": "./patch.pkg", "Type": "package" },
        { "Path": "./Overrides/", "Type": "discrete" },
        { "Path": "./asset.pkg", "Type": "package" },
        { "Path": "./", "Type": "discrete" }
    ]
}
```

Keep machine-specific paths local. For a temporary in-project copy, use
`CubeMiniGameAssets/Asset` without the leading `../`.
To check the default external models, run
`python Asset/convert_legacy_tzw_materials.py --check --root ../CubeMiniGameAssets/Asset`.

### Player saves

The client stores player data in `SavedData/` beside `EngineConfig.json`.
Manual saves live in `Save/<world>/`, automatic snapshots in
`AutoSave/<world>/`, and saved vehicles in `Vehicles/`. The builder grouping
preference and ImGui layout live in `SavedData/Config/`. Runtime logs go to
`Logs/`. Git ignores both `SavedData/` and `Logs/`.

Window and graphics settings are saved to the active `EngineConfig.json`.
The shipped client uses its own copy in `Shipping/`. The translation macros
return the original text. The client skips dictionary loading and export.

Manual saves are written to `SavedData/Pending/` before replacing the active
world. The previous copy is kept in `SavedData/Backup/<world>/`.

### Shipping a Windows build

Build the client first. Run [DoShipping.py](DoShipping.py) with 64-bit Windows
Python 3.14 to assemble `Shipping/` at the project root. CMake output stays in
`build/`. The default input is `build/windows-msvc/RelWithDebInfo`. Use
`--bin-dir build/ninja-multi/RelWithDebInfo` to select a different build.

| Command | Textures | Asset output |
| --- | --- | --- |
| `python DoShipping.py` | Cooked | `Shipping/asset.pkg` |
| `python DoShipping.py --no-cook` | Original | `Shipping/asset.pkg` |
| `python DoShipping.py --no-package` | Cooked | `Shipping/Asset/` |
| `python DoShipping.py --no-cook --no-package` | Original | `Shipping/Asset/` |

Cooking uses `texconv.exe` on `PATH` or in `Tool/` to convert PNG,
JPG and TGA textures outside `UITexture/` to DDS. Packaging and cooking can
also be enabled explicitly with `--package` and `--cook`. The script takes the
first copy of each relative filename from the configured loose asset directories.
It skips packages, the project root itself, developer tools and art sources.

Run `Shipping/Binaries/CubeClient.exe`. The generated `EngineConfig.json`
references only the shipped assets and `./` for loose runtime data. The
script includes the runtime DLLs, embedded Python standard library and `Data/`.
It recreates `Shipping/` on success and refuses to replace it if
`Shipping/SavedData/` or the old `Shipping/Data/PlayerData/` contains files.
Move those files outside `Shipping/` before rebuilding. The source configuration
and any existing project-root `asset.pkg` stay untouched.

### Some tools

<b>CubeModelConvertor</b>: CubeEngine's model convertor. https://github.com/tangziwen/CubeModelConvertor  
<b>CubeTracer</b>: a simple path-tracer. https://github.com/tangziwen/cubeTracer  
