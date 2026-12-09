#version 450 core
out vec4 FragColor;

uniform vec3 camPos;
uniform mat4 inverseView;
uniform mat4 inverseProj;
uniform vec2 resolution;

// 1-bit-per-cell 4x4x2 voxel bricks packed into 32-bit unsigned integers (GL_R32UI)
layout (binding = 0) uniform usampler3D gridVolume;

ivec3 wrapCoord(ivec3 c, ivec3 dim) {
    c += ivec3(lessThan(c, ivec3(0))) * dim;
    c -= ivec3(greaterThanEqual(c, dim)) * dim;
    return c;
}

uint sampleVoxelWrapped(ivec3 p, ivec3 gridSize) {
    p = wrapCoord(p, gridSize);
    ivec3 bp = p >> ivec3(2, 2, 1);
    ivec3 lp = p & ivec3(3, 3, 1);
    uint bitIdx = uint(lp.x | (lp.y << 2) | (lp.z << 4));
    return (texelFetch(gridVolume, bp, 0).r >> bitIdx) & 1u;
}

// Compute exact 26-neighbor count on the hit voxel using word-level bitmasks + bitCount
uint countNeighbors26(ivec3 hitPos, ivec3 packedDim) {
    ivec3 bp = hitPos >> ivec3(2, 2, 1);
    ivec3 lp = hitPos & ivec3(3, 3, 1);

    int bx[2]; uint xm[2]; int nx = 1;
    if (lp.x == 0)      { bx[0] = bp.x - 1; xm[0] = 0x8u; bx[1] = bp.x;     xm[1] = 0x3u; nx = 2; }
    else if (lp.x == 1) { bx[0] = bp.x;     xm[0] = 0x7u; }
    else if (lp.x == 2) { bx[0] = bp.x;     xm[0] = 0xEu; }
    else                { bx[0] = bp.x;     xm[0] = 0xCu; bx[1] = bp.x + 1; xm[1] = 0x1u; nx = 2; }

    int by[2]; uint ym[2]; int ny = 1;
    if (lp.y == 0)      { by[0] = bp.y - 1; ym[0] = 0x8u; by[1] = bp.y;     ym[1] = 0x3u; ny = 2; }
    else if (lp.y == 1) { by[0] = bp.y;     ym[0] = 0x7u; }
    else if (lp.y == 2) { by[0] = bp.y;     ym[0] = 0xEu; }
    else                { by[0] = bp.y;     ym[0] = 0xCu; by[1] = bp.y + 1; ym[1] = 0x1u; ny = 2; }

    int bz[2]; uint zm[2];
    if (lp.z == 0)      { bz[0] = bp.z - 1; zm[0] = 0x2u; bz[1] = bp.z;     zm[1] = 0x3u; }
    else                { bz[0] = bp.z;     zm[0] = 0x3u; bz[1] = bp.z + 1; zm[1] = 0x1u; }

    uint total = 0u;
    for (int iz = 0; iz < 2; iz++) {
        for (int iy = 0; iy < ny; iy++) {
            uint ySpread = (ym[iy] & 1u)
                         | ((ym[iy] & 2u) << 3u)
                         | ((ym[iy] & 4u) << 6u)
                         | ((ym[iy] & 8u) << 9u);
            for (int ix = 0; ix < nx; ix++) {
                uint xyMask = xm[ix] * ySpread;
                uint xyzMask = ((zm[iz] & 1u) != 0u ? xyMask : 0u)
                             | ((zm[iz] & 2u) != 0u ? (xyMask << 16u) : 0u);
                ivec3 coord = wrapCoord(ivec3(bx[ix], by[iy], bz[iz]), packedDim);
                uint word = texelFetch(gridVolume, coord, 0).r;
                total += uint(bitCount(word & xyzMask));
            }
        }
    }

    return total - 1u; // exclude the hit voxel itself
}

// On-the-fly ambient occlusion based on alive neighbors on the hit face plane
float calculateAO(ivec3 hitPos, ivec3 normal, ivec3 gridSize) {
    int solidNeighbors = 0;

    // find tangent axes based on normal
    ivec3 t1 = normal.yzx;
    ivec3 t2 = normal.zxy;

    ivec3 surface = hitPos + normal;

    for (int i = -1; i <= 1; i++) {
        for (int j = -1; j <= 1; j++) {
            if (i == 0 && j == 0) continue;

            ivec3 samplePos = surface + (t1 * i) + (t2 * j);
            solidNeighbors += int(sampleVoxelWrapped(samplePos, gridSize));
        }
    }

    // number of alive neighbors (0 - 8) -> brightness value (1.0 - 0.4)
    return 1.0 - (float(solidNeighbors) * 0.075);
}

void main()
{
    ivec3 packedDim = textureSize(gridVolume, 0);
    ivec3 gridSize  = packedDim * ivec3(4, 4, 2);

    // pixel coordinate -> ray direction
    vec2 uv = (gl_FragCoord.xy / resolution.xy) * 2.0 - 1.0;
    vec4 target = inverseProj * vec4(uv.x, uv.y, 1.0, 1.0);
    vec3 rayDirection = normalize((inverseView * vec4(normalize(target.xyz / target.w), 0.0)).xyz);

    vec3 safeRayDir = mix(rayDirection, vec3(1e-6), lessThan(abs(rayDirection), vec3(1e-6)));
    vec3 invRayDir  = 1.0 / safeRayDir;
    ivec3 rayStep   = ivec3(sign(safeRayDir));

    // assume grid is centered around (0, 0, 0) in the world
    vec3 rayOriginGrid = camPos + vec3(gridSize) * 0.5;

    // bounding box intersection
    vec3 boxMin = vec3(0.0);
    vec3 boxMax = vec3(gridSize);
    vec3 tMin = (boxMin - rayOriginGrid) * invRayDir;
    vec3 tMax = (boxMax - rayOriginGrid) * invRayDir;
    vec3 t1   = min(tMin, tMax);
    vec3 t2   = max(tMin, tMax);
    float tNear = max(max(t1.x, t1.y), t1.z);
    float tFar  = min(min(t2.x, t2.y), t2.z);

    // if ray misses the box we just draw the background
    if (tFar < 0.0 || tNear > tFar) {
        FragColor = vec4(0.05, 0.05, 0.08, 1.0);
        return;
    }

    // 2-level DDA: outer traversal skips empty 4x4x2 bricks in one fetch,
    // inner traversal steps through occupied bricks purely in registers
    vec3 voxelDeltaDist = abs(invRayDir);
    vec3 brickDeltaDist = abs(vec3(4.0, 4.0, 2.0) * invRayDir);

    float tEntry = max(0.0, tNear);
    ivec3 outerMask = ivec3(0);
    ivec3 brickCoord;

    if (tNear > 0.0) {
        if (t1.x > t1.y && t1.x > t1.z) {
            outerMask = ivec3(1, 0, 0);
        } else if (t1.y > t1.z) {
            outerMask = ivec3(0, 1, 0);
        } else {
            outerMask = ivec3(0, 0, 1);
        }

        vec3 startPos = rayOriginGrid + rayDirection * (tEntry + 1e-4);
        brickCoord = clamp(ivec3(floor(startPos * vec3(0.25, 0.25, 0.5))), ivec3(0), packedDim - ivec3(1));
        if (outerMask.x != 0) brickCoord.x = (rayStep.x > 0) ? 0 : (packedDim.x - 1);
        if (outerMask.y != 0) brickCoord.y = (rayStep.y > 0) ? 0 : (packedDim.y - 1);
        if (outerMask.z != 0) brickCoord.z = (rayStep.z > 0) ? 0 : (packedDim.z - 1);
    } else {
        brickCoord = clamp(ivec3(floor(rayOriginGrid * vec3(0.25, 0.25, 0.5))), ivec3(0), packedDim - ivec3(1));
    }

    vec3 nextBrickPlane = vec3(brickCoord + max(rayStep, ivec3(0))) * vec3(4.0, 4.0, 2.0);
    vec3 brickSideDist  = (nextBrickPlane - rayOriginGrid) * invRayDir;

    bool hit = false;
    ivec3 mapPos = ivec3(0);
    ivec3 hitMask = ivec3(0);

    int maxBrickSteps = packedDim.x + packedDim.y + packedDim.z + 2;
    for (int i = 0; i < maxBrickSteps; i++) {
        uint word = texelFetch(gridVolume, brickCoord, 0).r;

        if (word != 0u) {
            vec3 brickOrigin = vec3(brickCoord * ivec3(4, 4, 2));
            vec3 entryPos    = rayOriginGrid + rayDirection * tEntry;
            vec3 localPosF   = (entryPos + rayDirection * 1e-4) - brickOrigin;
            ivec3 localVoxel = clamp(ivec3(floor(localPosF)), ivec3(0), ivec3(3, 3, 1));

            if (outerMask.x != 0) localVoxel.x = (rayStep.x > 0) ? 0 : 3;
            if (outerMask.y != 0) localVoxel.y = (rayStep.y > 0) ? 0 : 3;
            if (outerMask.z != 0) localVoxel.z = (rayStep.z > 0) ? 0 : 1;

            vec3 nextVoxelPlane = brickOrigin + vec3(localVoxel + max(rayStep, ivec3(0)));
            vec3 innerSideDist  = (nextVoxelPlane - entryPos) * invRayDir;
            ivec3 innerMask = outerMask;

            for (int j = 0; j < 10; j++) {
                uint bitIdx = uint(localVoxel.x | (localVoxel.y << 2) | (localVoxel.z << 4));
                if (((word >> bitIdx) & 1u) != 0u) {
                    mapPos  = brickCoord * ivec3(4, 4, 2) + localVoxel;
                    hitMask = innerMask;
                    hit = true;
                    break;
                }

                if (innerSideDist.x < innerSideDist.y && innerSideDist.x < innerSideDist.z) {
                    innerMask = ivec3(1, 0, 0);
                    innerSideDist.x += voxelDeltaDist.x;
                    localVoxel.x += rayStep.x;
                } else if (innerSideDist.y < innerSideDist.z) {
                    innerMask = ivec3(0, 1, 0);
                    innerSideDist.y += voxelDeltaDist.y;
                    localVoxel.y += rayStep.y;
                } else {
                    innerMask = ivec3(0, 0, 1);
                    innerSideDist.z += voxelDeltaDist.z;
                    localVoxel.z += rayStep.z;
                }

                if (localVoxel.x < 0 || localVoxel.x > 3 ||
                    localVoxel.y < 0 || localVoxel.y > 3 ||
                    localVoxel.z < 0 || localVoxel.z > 1) {
                    break;
                }
            }

            if (hit) {
                break;
            }
        }

        // Advance outer brick DDA to next 4x4x2 brick
        if (brickSideDist.x < brickSideDist.y && brickSideDist.x < brickSideDist.z) {
            outerMask = ivec3(1, 0, 0);
            tEntry = brickSideDist.x;
            brickSideDist.x += brickDeltaDist.x;
            brickCoord.x += rayStep.x;
        } else if (brickSideDist.y < brickSideDist.z) {
            outerMask = ivec3(0, 1, 0);
            tEntry = brickSideDist.y;
            brickSideDist.y += brickDeltaDist.y;
            brickCoord.y += rayStep.y;
        } else {
            outerMask = ivec3(0, 0, 1);
            tEntry = brickSideDist.z;
            brickSideDist.z += brickDeltaDist.z;
            brickCoord.z += rayStep.z;
        }

        if (brickCoord.x < 0 || brickCoord.x >= packedDim.x ||
            brickCoord.y < 0 || brickCoord.y >= packedDim.y ||
            brickCoord.z < 0 || brickCoord.z >= packedDim.z) {
            break;
        }
    }

    // shading
    if (hit) {
        // normal is the inverse of the direction we stepped in when we hit the cell
        ivec3 normal = -hitMask * rayStep;

        // compute exact 26-neighbor density on the hit voxel
        uint neighbors = countNeighbors26(mapPos, packedDim);
        float heat = clamp(float(neighbors) / 26.0 * 1.5, 0.0, 1.0);

        // neighbor-driven color
        vec3 baseColor = mix(vec3(0.2, 0.8, 0.9), vec3(0.9, 0.2, 0.1), heat * 0.8);

        // directional light
        vec3 sunDirection = normalize(vec3(-0.8, -1.0, -0.3));
        float diffuse = max(dot(vec3(normal), -sunDirection), 0.1); // 0.1 is the ambient light

        // ambient occlusion
        float ao = calculateAO(mapPos, normal, gridSize);

        // find distance for fog
        float dist = length((vec3(mapPos) + vec3(0.5)) - rayOriginGrid);

        vec3 finalColor = baseColor * diffuse * ao;

        // distance fog
        float fogFactor = exp(-dist * 0.0005);
        finalColor = mix(vec3(0.05, 0.05, 0.08), finalColor, clamp(fogFactor, 0.0, 1.0));
        FragColor = vec4(finalColor, 1.0);
    } else {
        FragColor = vec4(0.05, 0.05, 0.08, 1.0); // background color
    }
}
