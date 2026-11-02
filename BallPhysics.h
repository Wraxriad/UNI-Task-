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

    float radius = 0.5f;
    float gravity = -9.81f;
    float frictionCoeff = 0.05f; // Rolling resistance / friction
    bool isRolling = true;       // Set false for pure sliding

    int currentTriangleIndex = -1;

    // Spatial Grid variables for instant O(1) triangle lookups (eliminates lag)
    bool gridBuilt = false;
    int gridResolution = 100; // 100x100 grid cells
    glm::vec2 gridMin{0.0f}, gridMax{0.0f}, cellSize{1.0f};
    std::vector<std::vector<int>> gridCells;

    // Helper: calculate normal of triangle (CCW order)
    static glm::vec3 calculateNormal(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        return glm::normalize(glm::cross(b - a, c - a));
    }

    // Helper: 2D Barycentric coordinates on the XZ plane
    static glm::vec3 barycentric(glm::vec2 p, glm::vec2 a, glm::vec2 b, glm::vec2 c) {
        glm::vec2 v0 = b - a, v1 = c - a, v2 = p - a;
        float den = v0.x * v1.y - v1.x * v0.y;
        if (std::abs(den) < 1e-6f) return glm::vec3(-1.0f); // Degenerate

        float v = (v2.x * v1.y - v1.x * v2.y) / den;
        float w = (v0.x * v2.y - v2.x * v0.y) / den;
        float u = 1.0f - v - w;
        return glm::vec3(u, v, w);
    }

    // Helper: find the closest point on a 2D line segment (from p0 to p1)
    static glm::vec2 closestPointOnSegment(glm::vec2 p, glm::vec2 p0, glm::vec2 p1) {
        glm::vec2 v = p1 - p0;
        float lenSq = glm::dot(v, v);
        if (lenSq < 1e-6f) return p0;
        float t = std::clamp(glm::dot(p - p0, v) / lenSq, 0.0f, 1.0f);
        return p0 + t * v;
    }

    // Builds a fast 2D spatial grid over the terrain's local coordinates
    void buildSpatialGrid(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        if (vertices.empty() || indices.empty()) return;

        gridMin = glm::vec2(1e9f);
        gridMax = glm::vec2(-1e9f);

        for (const auto& v : vertices) {
            gridMin.x = std::min(gridMin.x, v.position.x);
            gridMin.y = std::min(gridMin.y, v.position.z);
            gridMax.x = std::max(gridMax.x, v.position.x);
            gridMax.y = std::max(gridMax.y, v.position.z);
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

    // Searches only local triangles relevant to point localXZ
    int findTriangleLocal(glm::vec2 localXZ, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        // 1. Check current triangle first (most frames, ball remains on the same triangle)
        if (currentTriangleIndex >= 0 && currentTriangleIndex * 3 + 2 < (int)indices.size()) {
            const glm::vec3& a = vertices[indices[currentTriangleIndex * 3 + 0]].position;
            const glm::vec3& b = vertices[indices[currentTriangleIndex * 3 + 1]].position;
            const glm::vec3& c = vertices[indices[currentTriangleIndex * 3 + 2]].position;

            glm::vec3 bary = barycentric(localXZ, glm::vec2(a.x, a.z), glm::vec2(b.x, b.z), glm::vec2(c.x, c.z));
            if (bary.x >= 0.0f && bary.y >= 0.0f && bary.z >= 0.0f) {
                return currentTriangleIndex;
            }
        }

        // 2. Check the specific cell in the grid
        int cellX = static_cast<int>((localXZ.x - gridMin.x) / cellSize.x);
        int cellZ = static_cast<int>((localXZ.y - gridMin.y) / cellSize.y);

        if (cellX >= 0 && cellX < gridResolution && cellZ >= 0 && cellZ < gridResolution) {
            const auto& cellTris = gridCells[cellZ * gridResolution + cellX];
            for (int triIdx : cellTris) {
                const glm::vec3& a = vertices[indices[triIdx * 3 + 0]].position;
                const glm::vec3& b = vertices[indices[triIdx * 3 + 1]].position;
                const glm::vec3& c = vertices[indices[triIdx * 3 + 2]].position;

                glm::vec3 bary = barycentric(localXZ, glm::vec2(a.x, a.z), glm::vec2(b.x, b.z), glm::vec2(c.x, c.z));
                if (bary.x >= 0.0f && bary.y >= 0.0f && bary.z >= 0.0f) {
                    return triIdx;
                }
            }
        }
        return -1; // Outside terrain
    }

    // Step physics forward in time by dt seconds
    void update(float dt,
                const std::vector<Vertex>& vertices,
                const std::vector<uint32_t>& indices,
                const glm::mat4& terrainModelMatrix)
    {
        if (!gridBuilt) {
            buildSpatialGrid(vertices, indices);
        }

        glm::mat4 invModel = glm::inverse(terrainModelMatrix);
        glm::vec3 g(0.0f, gravity, 0.0f);

        // If the ball has no triangle, locate it once
        if (currentTriangleIndex == -1) {
            glm::vec3 localPos = glm::vec3(invModel * glm::vec4(position, 1.0f));
            currentTriangleIndex = findTriangleLocal(glm::vec2(localPos.x, localPos.z), vertices, indices);
        }

        if (currentTriangleIndex != -1) {
            size_t triIdx = currentTriangleIndex * 3;
            glm::vec3 a = glm::vec3(terrainModelMatrix * glm::vec4(vertices[indices[triIdx + 0]].position, 1.0f));
            glm::vec3 b = glm::vec3(terrainModelMatrix * glm::vec4(vertices[indices[triIdx + 1]].position, 1.0f));
            glm::vec3 c = glm::vec3(terrainModelMatrix * glm::vec4(vertices[indices[triIdx + 2]].position, 1.0f));

            glm::vec3 normal = calculateNormal(a, b, c);
            if (normal.y < 0.0f) normal = -normal; // Ensure normal points upward

            // Newton's 2nd Law on the triangle slope:
            glm::vec3 a_slide = g - glm::dot(g, normal) * normal;
            acceleration = isRolling ? (5.0f / 7.0f) * a_slide : a_slide;

            glm::vec3 pushOnSlope = inputForce - glm::dot(inputForce, normal) * normal;
            acceleration += pushOnSlope;

            // Friction opposing velocity
            if (glm::length(velocity) > 1e-4f) {
                acceleration -= frictionCoeff * std::abs(glm::dot(g, normal)) * glm::normalize(velocity);
            }

            // Calculate prospective new velocity and position
            glm::vec3 newVelocity = velocity + acceleration * dt;
            newVelocity = newVelocity - glm::dot(newVelocity, normal) * normal;
            glm::vec3 newPosition = position + newVelocity * dt;

            // Check if prospective position is still inside the terrain
            glm::vec3 candidateLocal = glm::vec3(invModel * glm::vec4(newPosition, 1.0f));
            int nextTri = findTriangleLocal(glm::vec2(candidateLocal.x, candidateLocal.z), vertices, indices);

            if (nextTri != -1) {
                // Ball is safely on the terrain
                currentTriangleIndex = nextTri;
                velocity = newVelocity;
                position = newPosition;

                // Clamp height to the triangle surface + radius
                size_t activeTri = currentTriangleIndex * 3;
                glm::vec3 ta = glm::vec3(terrainModelMatrix * glm::vec4(vertices[indices[activeTri + 0]].position, 1.0f));
                glm::vec3 tb = glm::vec3(terrainModelMatrix * glm::vec4(vertices[indices[activeTri + 1]].position, 1.0f));
                glm::vec3 tc = glm::vec3(terrainModelMatrix * glm::vec4(vertices[indices[activeTri + 2]].position, 1.0f));

                glm::vec3 bary = barycentric(glm::vec2(position.x, position.z),
                                             glm::vec2(ta.x, ta.z),
                                             glm::vec2(tb.x, tb.z),
                                             glm::vec2(tc.x, tc.z));

                float surfaceY = bary.x * ta.y + bary.y * tb.y + bary.z * tc.y;
                position.y = surfaceY + radius;
            } else {
                // === STOP AT THE EDGE: PREVENT FALLING OFF ===
                glm::vec2 p(position.x, position.z);
                glm::vec2 e1 = closestPointOnSegment(p, glm::vec2(a.x, a.z), glm::vec2(b.x, b.z));
                glm::vec2 e2 = closestPointOnSegment(p, glm::vec2(b.x, b.z), glm::vec2(c.x, c.z));
                glm::vec2 e3 = closestPointOnSegment(p, glm::vec2(c.x, c.z), glm::vec2(a.x, a.z));

                float d1 = glm::distance(p, e1);
                float d2 = glm::distance(p, e2);
                float d3 = glm::distance(p, e3);

                glm::vec2 edgePoint = e1;
                if (d2 < d1 && d2 < d3) edgePoint = e2;
                else if (d3 < d1 && d3 < d2) edgePoint = e3;

                position.x = edgePoint.x;
                position.z = edgePoint.y;

                // Kill movement completely so the ball stops
                velocity = glm::vec3(0.0f);
                acceleration = glm::vec3(0.0f);
            }
        }
    }
};