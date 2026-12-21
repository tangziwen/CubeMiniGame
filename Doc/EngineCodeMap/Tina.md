# CubeEngine/EngineSrc/Tina

## Role

Small custom scripting language pipeline: value model, tokenizer, parser, compiler, and runtime VM.

## Important Objects

- `TinaVal` carries scalars, arrays, functions and segmented reference values. `TinaAddressRegion` identifies global, stack, array-element and code addresses.
- `TinaStorage.cpp` implements contiguous value storage, registration of address-taken slots, stack cursors and reference invalidation.
- `TinaTokenizer`: source string to token list.
- `TinaParser`: recursive-descent parser producing `TinaASTNode`.
- `TinaCompiler`: AST to three-address-like IL commands and `TinaProgram`.
- `TinaBytecode.h` exposes `serializeTinaProgram` and `unserializeTinaProgram` for persisting executable IL and restoring a `TinaProgram`.
- `TinaRunTime` binds host inputs to numeric global slots and executes register IL. `CALL` and `RET` manage the single return-PC slot on the data stack and use it for stack traces.
- `TinaProgram`, `TinaFunctionInfo`, `ILCmd` and `ILLocationKind` define global symbols, function layouts, instructions and direct or indirect addressing.
