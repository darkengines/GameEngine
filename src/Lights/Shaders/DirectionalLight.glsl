#include "../../Graphics/Shaders/StoreItemLocation.glsl"

struct DirectionalLight {
    StoreItemLocation lightStoreItemLocation;
    StoreItemLocation spatialStoreItemLocation;
    StoreItemLocation cascadeStoreItemLocations[4];
    vec4 cascadeSplits;
    uint cascadeCount;
    uint padding0;
    uint padding1;
    uint padding2;
};
