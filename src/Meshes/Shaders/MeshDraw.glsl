#include "../../Graphics/Shaders/StoreItemLocation.glsl"

struct MeshDraw {
    StoreItemLocation meshItemLocation;
    StoreItemLocation nodeItemLocation;
    StoreItemLocation cameraItemLocation;
    // Per-draw material (mesh's own, unless the instance overrides it).
    StoreItemLocation materialItemLocation;
};