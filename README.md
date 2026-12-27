# Unspaghetti

Turns spaghetti Blueprints into readable ones: moves nodes, draws titled boxes, takes wires out from behind nodes. Never touches the logic.

This first commit is the layout engine: plain C++17, no Unreal needed, with its tests. The Unreal editor plugin follows.

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

MIT licensed.
