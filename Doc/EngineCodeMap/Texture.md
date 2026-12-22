# CubeEngine/EngineSrc/Texture

## Role

CPU-side texture objects, texture caching, atlases, and texture frames.

## Important Objects

- `Texture`: owns device textures loaded from files or raw data and retires them after the last owner releases them. `setTextureId()` borrows an external device texture.
- `TextureMgr`: singleton cache for 2D textures, async load, cubemaps, and single-cubemap files.
- `TextureAtlas`: sheet texture plus named `TextureFrame` lookup.
- `TextureFrame`: UV/rect frame data inside an atlas.
