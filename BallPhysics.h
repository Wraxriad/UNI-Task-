#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <vector>
#include <algorithm>
#include <cmath>
#include "mesh.h"

struct Triangle {
    glm::vec3 a, b, c;
    glm::vec3 normal;
};

class BallPhysics {
public:
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    glm::vec3 acceleration{0.0f};
    glm::vec3 inputForce{0.0f};

    float radius = 0.3f;
    float gravity = -9.81f;
    float frictionCoeff = 0.05f;

    // === High Friction Blue Zone ===
    glm::vec2 frictionZoneCenter{0.0f};
    float frictionZoneRadius{0.0f};
    float frictionZoneCoeff = 0.65f;
    bool isInFrictionZone = false;

    float wallRestitution = 0.4f;
    float wallFriction = 0.85f;

    bool isRolling = true;
    bool isGrabbed = false;
    bool isAirborne = false;
    int currentTriangleIndex = -1;

    bool gridBuilt = false;
    int gridResolution = 100;
    glm::vec2 gridMin{0.0f}, gridMax{0.0f}, cellSize{1.0f};
    std::vector<std::vector<int>> gridCells;

    static glm::vec3 calculateNormal(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        return glm::normalize(glm::cross(b - a, c - a));
    }

    static glm::vec3 barycentric(glm::vec2 p, glm::vec2 a, glm::vec2 b, glm::vec2 c) {
        glm::vec2 v0 = b - a, v1 = c - a, v2 = p - a;
        float den = v0.x * v1.y - v1.x * v0.y;
        if (std::abs(den) < 1e-6f) return glm::vec3(-1.0f);

        float v = (v2.x * v1.y - v1.x * v2.y) / den;
        float w = (v0.x * v2.y - v2.x * v0.y) / den;
        float u = 1.0f - v - w;
        return glm::vec3(u, v, w);
    }

    // === SPHERE-SPHERE COLLISION RESOLUTION ===
    static void resolveCollision(BallPhysics& b1, BallPhysics& b2, float restitution = 0.75f) {
        glm::vec3 delta = b2.position - b1.position;
        float dist = glm::length(delta);
        float minDist = b1.radius + b2.radius;

        if (dist < minDist && dist > 1e-5f) {
            glm::vec3 normal = delta / dist;
            float overlap = minDist - dist;

            b1.position -= normal * (overlap * 0.5f);
            b2.position += normal * (overlap * 0.5f);

            glm::vec3 relVel = b2.velocity - b1.velocity;
            float velAlongNormal = glm::dot(relVel, normal);

            if (velAlongNormal < 0.0f) {
                float impulse = -(1.0f + restitution) * velAlongNormal * 0.5f;
                b1.velocity -= normal * impulse;
                b2.velocity += normal * impulse;
            }
        }
    }

    void buildSpatialGrid(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        if (vertices.empty() || indices.empty()) return;

        gridMin = glm::vec2(1e9f);
        gridMax = glm::vec2(-1e9f);

        glm::vec2 blueSum{0.0f};
        int blueCount = 0;

        for (const auto& v : vertices) {
            gridMin.x = std::min(gridMin.x, v.position.x);
            gridMin.y = std::min(gridMin.y, v.position.z);
            gridMax.x = std::max(gridMax.x, v.position.x);
            gridMax.y = std::max(gridMax.y, v.position.z);

            if (v.color.b > 0.65f && v.color.r < 0.25f) {
                blueSum += glm::vec2(v.position.x, v.position.z);
                blueCount++;
            }
        }

        if (blueCount > 0) {
            frictionZoneCenter = blueSum / static_cast<float>(blueCount);
            float maxR = 0.0f;
            for (const auto& v : vertices) {
                if (v.color.b > 0.65f && v.color.r < 0.25f) {
                    maxR = std::max(maxR, glm::distance(glm::vec2(v.position.x, v.position.z), frictionZoneCenter));
                }
            }
            frictionZoneRadius = maxR;
        }

        glm::vec2 size = (gridMax - gridMin) + glm::vec2(0.01f);
        cellSize = size / static_cast<float>(gridResolution);
        gridCells.assign(gridResolution * gridResolution, {});

        for (size_t i = 0; i < indices.size(); i += 3) {
            int triIdx = static_cast<int>(i / 3);
            const glm::vec3& a = vertices[indices[i + 0]].position;
            const glm::vec3& b = vertices[indices[i + 1]].position;
            const glm::vec3& c = vertices[indices[i + 2]].position;

            float minX = std::min({a.x, b.x, c.x});
            float maxX = std::max({a.x, b.x, c.x});
            float minZ = std::min({a.z, b.z, c.z});
            float maxZ = std::max({a.z, b.z, c.z});

            int startX = std::clamp(static_cast<int>((minX - gridMin.x) / cellSize.x), 0, gridResolution - 1);
            int endX   = std::clamp(static_cast<int>((maxX - gridMin.x) / cellSize.x), 0, gridResolution - 1);
            int startZ = std::clamp(static_cast<int>((minZ - gridMin.y) / cellSize.y), 0, gridResolution - 1);
            int endZ   = std::clamp(static_cast<int>((maxZ - gridMin.y) / cellSize.y), 0, gridResolution - 1);

            for (int z = startZ; z <= endZ; ++z) {
                for (int x = startX; x <= endX; ++x) {
                    gridCells[z * gridResolution + x].push_back(triIdx);
                }
            }
        }
        gridBuilt = true;
    }

    int findTriangleLocal(glm::vec2 localXZ, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        if (currentTriangleIndex >= 0 && currentTriangleIndex * 3 + 2 < (int)indices.size()) {
            const glm::vec3& a = vertices[indices[currentTriangleIndex * 3 + 0]].position;
            const glm::vec3& b = vertices[indices[currentTriangleIndex * 3 + 1]].position;
            const glm::vec3& c = vertices[indices[currentTriangleIndex * 3 + 2]].position;

            glm::vec3 bary = barycentric(localXZ, glm::vec2(a.x, a.z), glm::vec2(b.x, b.z), glm::vec2(c.x, c.z));
            if (bary.x >= -0.05f && bary.y >= -0.05f && bary.z >= -0.05f) {
                return currentTriangleIndex;
            }
        }

        if (!gridBuilt) return -1;

        int centerCellX = static_cast<int>((localXZ.x - gridMin.x) / cellSize.x);
        int centerCellZ = static_cast<int>((localXZ.y - gridMin.y) / cellSize.y);

        centerCellX = std::clamp(centerCellX, 0, gridResolution - 1);
        centerCellZ = std::clamp(centerCellZ, 0, gridResolution - 1);

        for (int dz = -1; dz <= 1; ++dz) {
            int cz = centerCellZ + dz;
            if (cz < 0 || cz >= gridResolution) continue;
            for (int dx = -1; dx <= 1; ++dx) {
                int cx = centerCellX + dx;
                if (cx < 0 || cx >= gridResolution) continue;

                const auto& cellTris = gridCells[cz * gridResolution + cx];
                for (int triIdx : cellTris) {
                    const glm::vec3& a = vertices[indices[triIdx * 3 + 0]].position;
                    const glm::vec3& b = vertices[indices[triIdx * 3 + 1]].position;
                    const glm::vec3& c = vertices[indices[triIdx * 3 + 2]].position;

                    glm::vec3 bary = barycentric(localXZ, glm::vec2(a.x, a.z), glm::vec2(b.x, b.z), glm::vec2(c.x, c.z));
                    if (bary.x >= -0.02f && bary.y >= -0.02f && bary.z >= -0.02f) {
                        return triIdx;
                    }
                }
            }
        }
        return -1;
    }

    void update(float dt,
                const std::vector<Vertex>& vertices,
                const std::vector<uint32_t>& indices,
                const glm::mat4& terrainModelMatrix)
    {
        if (isGrabbed) {
            velocity = glm::vec3(0.0f);
            acceleration = glm::vec3(0.0f);
            currentTriangleIndex = -1;
            isInFrictionZone = false;
            return;
        }

        if (!gridBuilt) {
            buildSpatialGrid(vertices, indices);
        }

        glm::mat4 invModel = glm::inverse(terrainModelMatrix);
        glm::vec3 g(0.0f, gravity, 0.0f);

        // === AIRBORNE PHYSICS ===
        if (isAirborne || currentTriangleIndex == -1) {
            isInFrictionZone = false;
            velocity += g * dt;
            position += velocity * dt;

            glm::vec3 localPos = glm::vec3(invModel * glm::vec4(position, 1.0f));
            int tri = findTriangleLocal(glm::vec2(localPos.x, localPos.z), vertices, indices);

            if (tri != -1) {
                const glm::vec3& a = vertices[indices[tri * 3 + 0]].position;
                const glm::vec3& b = vertices[indices[tri * 3 + 1]].position;
                const glm::vec3& c = vertices[indices[tri * 3 + 2]].position;

                glm::vec3 bary = barycentric(glm::vec2(localPos.x, localPos.z),
                                             glm::vec2(a.x, a.z),
                                             glm::vec2(b.x, b.z),
                                             glm::vec2(c.x, c.z));
                bary.x = std::max(0.0f, bary.x);
                bary.y = std::max(0.0f, bary.y);
                bary.z = std::max(0.0f, bary.z);
                float sum = bary.x + bary.y + bary.z;
                if (sum > 1e-5f) bary /= sum;

                float localY = bary.x * a.y + bary.y * b.y + bary.z * c.y;
                glm::vec3 worldGround = glm::vec3(terrainModelMatrix * glm::vec4(localPos.x, localY, localPos.z, 1.0f));
                float surfaceY = worldGround.y;

                if (position.y <= surfaceY + radius) {
                    position.y = surfaceY + radius;
                    velocity.y = 0.0f;
                    isAirborne = false;
                    currentTriangleIndex = tri;
                }
            } else {
                glm::vec2 localCenter = (gridMin + gridMax) * 0.5f;
                glm::vec3 worldCenter = glm::vec3(terrainModelMatrix * glm::vec4(localCenter.x, 0.0f, localCenter.y, 1.0f));

                glm::vec3 inwardDir = worldCenter - position;
                inwardDir.y = 0.0f;
                if (glm::length(inwardDir) > 1e-4f) {
                    inwardDir = glm::normalize(inwardDir);
                    float vDotN = glm::dot(velocity, inwardDir);
                    if (vDotN < 0.0f) {
                        glm::vec3 vPerp = vDotN * inwardDir;
                        velocity = (velocity - vPerp) - vPerp * wallRestitution;
                    }
                    position += inwardDir * 0.1f;
                }
            }
            return;
        }

        // === ROLLING PHYSICS ===
        if (currentTriangleIndex != -1) {
            size_t triIdx = currentTriangleIndex * 3;
            glm::vec3 a = glm::vec3(terrainModelMatrix * glm::vec4(vertices[indices[triIdx + 0]].position, 1.0f));
            glm::vec3 b = glm::vec3(terrainModelMatrix * glm::vec4(vertices[indices[triIdx + 1]].position, 1.0f));
            glm::vec3 c = glm::vec3(terrainModelMatrix * glm::vec4(vertices[indices[triIdx + 2]].position, 1.0f));

            glm::vec3 normal = calculateNormal(a, b, c);
            if (normal.y < 0.0f) normal = -normal;

            glm::vec3 a_slide = g - glm::dot(g, normal) * normal;
            acceleration = isRolling ? (5.0f / 7.0f) * a_slide : a_slide;

            glm::vec3 pushOnSlope = inputForce - glm::dot(inputForce, normal) * normal;
            acceleration += pushOnSlope;

            float currentFriction = frictionCoeff;
            if (frictionZoneRadius > 0.0f) {
                glm::vec3 currentLocal = glm::vec3(invModel * glm::vec4(position, 1.0f));
                float distToZone = glm::distance(glm::vec2(currentLocal.x, currentLocal.z), frictionZoneCenter);
                if (distToZone <= frictionZoneRadius) {
                    isInFrictionZone = true;
                    float blend = glm::clamp((frictionZoneRadius - distToZone) / (frictionZoneRadius * 0.25f), 0.0f, 1.0f);
                    currentFriction = glm::mix(frictionCoeff, frictionZoneCoeff, blend);
                } else {
                    isInFrictionZone = false;
                }
            } else {
                isInFrictionZone = false;
            }

            if (glm::length(velocity) > 1e-4f) {
                acceleration -= currentFriction * std::abs(glm::dot(g, normal)) * glm::normalize(velocity);
            }

            glm::vec3 newVelocity = velocity + acceleration * dt;
            newVelocity = newVelocity - glm::dot(newVelocity, normal) * normal;

            if (isInFrictionZone) {
                newVelocity *= 0.92f;
            }

            if (glm::length(inputForce) < 1e-4f && glm::dot(velocity, newVelocity) < 0.0f) {
                newVelocity = glm::vec3(0.0f);
            }

            glm::vec3 newPosition = position + newVelocity * dt;

            glm::vec3 candidateLocal = glm::vec3(invModel * glm::vec4(newPosition, 1.0f));
            int nextTri = findTriangleLocal(glm::vec2(candidateLocal.x, candidateLocal.z), vertices, indices);

            if (nextTri != -1) {
                currentTriangleIndex = nextTri;
                velocity = newVelocity;
                position = newPosition;

                const glm::vec3& aLocal = vertices[indices[currentTriangleIndex * 3 + 0]].position;
                const glm::vec3& bLocal = vertices[indices[currentTriangleIndex * 3 + 1]].position;
                const glm::vec3& cLocal = vertices[indices[currentTriangleIndex * 3 + 2]].position;

                glm::vec3 bary = barycentric(glm::vec2(candidateLocal.x, candidateLocal.z),
                                             glm::vec2(aLocal.x, aLocal.z),
                                             glm::vec2(bLocal.x, bLocal.z),
                                             glm::vec2(cLocal.x, cLocal.z));
                bary.x = std::max(0.0f, bary.x);
                bary.y = std::max(0.0f, bary.y);
                bary.z = std::max(0.0f, bary.z);
                float sum = bary.x + bary.y + bary.z;
                if (sum > 1e-5f) bary /= sum;

                float localY = bary.x * aLocal.y + bary.y * bLocal.y + bary.z * cLocal.y;
                glm::vec3 worldGround = glm::vec3(terrainModelMatrix * glm::vec4(candidateLocal.x, localY, candidateLocal.z, 1.0f));
                position.y = worldGround.y + radius;
            } else {
                glm::vec2 localCenter = (gridMin + gridMax) * 0.5f;
                glm::vec3 worldCenter = glm::vec3(terrainModelMatrix * glm::vec4(localCenter.x, candidateLocal.y, localCenter.y, 1.0f));

                glm::vec3 wallNormal = worldCenter - position;
                wallNormal.y = 0.0f;
                if (glm::length(wallNormal) > 1e-4f) {
                    wallNormal = glm::normalize(wallNormal);
                } else {
                    wallNormal = glm::vec3(0.0f, 0.0f, 1.0f);
                }

                float vDotN = glm::dot(newVelocity, wallNormal);
                if (vDotN < 0.0f) {
                    glm::vec3 vPerp = vDotN * wallNormal;
                    glm::vec3 vPara = newVelocity - vPerp;
                    velocity = vPara * wallFriction - vPerp * wallRestitution;
                } else {
                    velocity = newVelocity;
                }

                position += wallNormal * 0.05f;

                isAirborne = false;

                const glm::vec3& aLocal = vertices[indices[currentTriangleIndex * 3 + 0]].position;
                const glm::vec3& bLocal = vertices[indices[currentTriangleIndex * 3 + 1]].position;
                const glm::vec3& cLocal = vertices[indices[currentTriangleIndex * 3 + 2]].position;

                glm::vec3 localPos = glm::vec3(invModel * glm::vec4(position, 1.0f));
                glm::vec3 bary = barycentric(glm::vec2(localPos.x, localPos.z),
                                             glm::vec2(aLocal.x, aLocal.z),
                                             glm::vec2(bLocal.x, bLocal.z),
                                             glm::vec2(cLocal.x, cLocal.z));
                bary.x = std::max(0.0f, bary.x);
                bary.y = std::max(0.0f, bary.y);
                bary.z = std::max(0.0f, bary.z);
                float sum = bary.x + bary.y + bary.z;
                if (sum > 1e-5f) bary /= sum;

                float localY = bary.x * aLocal.y + bary.y * bLocal.y + bary.z * cLocal.y;
                glm::vec3 worldGround = glm::vec3(terrainModelMatrix * glm::vec4(localPos.x, localY, localPos.z, 1.0f));
                position.y = worldGround.y + radius;
            }
        }
    }
};