#include "BSplineSurface.h"
#include "Utilities.h"
#include "Logger.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>

void BSplineSurface::initKnotVectors()
{
    mu.clear();
    mv.clear();

    for (int i = 0; i <= d_u; i++) mu.push_back(0.0f);
    for (int i = 1; i < n_u - d_u; i++) mu.push_back(static_cast<float>(i));
    float maxU = static_cast<float>(n_u - d_u);
    for (int i = 0; i <= d_u; i++) mu.push_back(maxU);

    for (int i = 0; i <= d_v; i++) mv.push_back(0.0f);
    for (int i = 1; i < n_v - d_v; i++) mv.push_back(static_cast<float>(i));
    float maxV = static_cast<float>(n_v - d_v);
    for (int i = 0; i <= d_v; i++) mv.push_back(maxV);
}

int BSplineSurface::findKnotInterval(const std::vector<float>& knots, int degree, int numControlPoints, float t)
{
    if (t >= knots[numControlPoints]) return numControlPoints - 1;
    if (t <= knots[degree]) return degree;

    int low = degree;
    int high = numControlPoints;
    int mid = (low + high) / 2;

    while (t < knots[mid] || t >= knots[mid + 1]) {
        if (t < knots[mid]) high = mid;
        else low = mid;
        mid = (low + high) / 2;
    }
    return mid;
}

BSplineSurface::BSplineSurface(const std::string& pointsFileName, int controlPointsU, int controlPointsV, float stepH)
    : n_u(controlPointsU), n_v(controlPointsV)
{
    std::string fullPath = PATH + "PointsFromLaz/" + pointsFileName;
    std::ifstream file(fullPath);

    if (!file.is_open()) {
        Logger::getInstance().logText("BSplineSurface: Could not open " + pointsFileName, Logger::LogType::ERR);
        return;
    }

    std::string line;
    std::getline(file, line);
    std::getline(file, line);

    bool firstPoint = true;
    glm::dvec3 offset(0.0);
    float scale = 0.001f;

    struct RawPt { float x, y, z; };
    std::vector<RawPt> rawPoints;

    float minX = 1e9f, maxX = -1e9f;
    float minZ = 1e9f, maxZ = -1e9f;
    float minY = 1e9f, maxY = -1e9f;

    while (std::getline(file, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        double rx, ry, rz;
        if (!(ss >> rx >> ry >> rz)) continue;

        if (firstPoint) {
            offset = glm::dvec3(rx, ry, rz);
            firstPoint = false;
        }

        float x = static_cast<float>((rx - offset.x) * scale);
        float y = static_cast<float>((rz - offset.z) * scale);
        float z = static_cast<float>((ry - offset.y) * scale);

        rawPoints.push_back({x, y, z});

        minX = std::min(minX, x); maxX = std::max(maxX, x);
        minY = std::min(minY, y); maxY = std::max(maxY, y);
        minZ = std::min(minZ, z); maxZ = std::max(maxZ, z);
    }
    file.close();

    initKnotVectors();

    mc.assign(n_u * n_v, glm::vec3(0.0f));
    std::vector<float> heightSums(n_u * n_v, 0.0f);
    std::vector<float> maxHeights(n_u * n_v, -1e9f);
    std::vector<int> counts(n_u * n_v, 0);

    float rangeX = (maxX - minX > 1e-4f) ? (maxX - minX) : 1.0f;
    float rangeZ = (maxZ - minZ > 1e-4f) ? (maxZ - minZ) : 1.0f;

    for (const auto& pt : rawPoints) {
        int uIdx = std::clamp(static_cast<int>(((pt.x - minX) / rangeX) * (n_u - 1)), 0, n_u - 1);
        int vIdx = std::clamp(static_cast<int>(((pt.z - minZ) / rangeZ) * (n_v - 1)), 0, n_v - 1);
        int idx = vIdx * n_u + uIdx;

        heightSums[idx] += pt.y;
        maxHeights[idx] = std::max(maxHeights[idx], pt.y);
        counts[idx]++;
    }

    float avgFallbackY = (minY + maxY) * 0.5f;
    for (int j = 0; j < n_v; j++) {
        for (int i = 0; i < n_u; i++) {
            int idx = j * n_u + i;
            float worldX = minX + (static_cast<float>(i) / (n_u - 1)) * rangeX;
            float worldZ = minZ + (static_cast<float>(j) / (n_v - 1)) * rangeZ;

            float worldY = avgFallbackY;
            if (counts[idx] > 0) {
                float avgY = heightSums[idx] / counts[idx];
                worldY = glm::mix(avgY, maxHeights[idx], 0.6f);
            }

            mc[idx] = glm::vec3(worldX, worldY, worldZ);
        }
    }
    for (int j = 0; j < n_v; j++) {
        for (int i = 0; i < n_u; i++) {
            int idx = j * n_u + i;
            if (counts[idx] == 0) {
                float sum = 0.0f;
                int validNeighbours = 0;
                for (int dj = -1; dj <= 1; dj++) {
                    for (int di = -1; di <= 1; di++) {
                        int ni = i + di;
                        int nj = j + dj;
                        if (ni >= 0 && ni < n_u && nj >= 0 && nj < n_v && counts[nj * n_u + ni] > 0) {
                            sum += mc[nj * n_u + ni].y;
                            validNeighbours++;
                        }
                    }
                }
                if (validNeighbours > 0) {
                    mc[idx].y = sum / validNeighbours;
                }
            }
        }
    }

    // === DEFINE FRICTION ZONE BEFORE BUILDING THE MESH ===
    float centerX = (minX + maxX) * 0.5f;
    float centerZ = (minZ + maxZ) * 0.5f;
    mFrictionZoneCenter = glm::vec2(centerX + rangeX * 0.12f, centerZ + rangeZ * 0.12f);
    mFrictionZoneRadius = std::min(rangeX, rangeZ) * 0.16f;

    makeBiquadraticSurface(stepH);

    Logger::getInstance().logText("B-Spline smoothed terrain generated: " +
                                      std::to_string(mVertices.size()) + " vertices, " +
                                      std::to_string(mIndices.size() / 3) + " triangles.", Logger::LogType::HIGHLIGHT);
}

std::pair<glm::vec3, glm::vec3> BSplineSurface::B2(float tu, float tv, int my_u, int my_v)
{
    glm::vec3 Bu(0.0f), Bv(0.0f);

    float den11_u = mu[my_u + 1] - mu[my_u];
    float w11_u = (std::abs(den11_u) > 1e-6f) ? (tu - mu[my_u]) / den11_u : 0.0f;
    float den12_u = mu[my_u + 1] - mu[my_u - 1];
    float w12_u = (std::abs(den12_u) > 1e-6f) ? (tu - mu[my_u - 1]) / den12_u : 0.0f;
    float den22_u = mu[my_u + 2] - mu[my_u];
    float w22_u = (std::abs(den22_u) > 1e-6f) ? (tu - mu[my_u]) / den22_u : 0.0f;

    Bu.x = (1.0f - w12_u) * (1.0f - w11_u);
    Bu.y = w12_u * (1.0f - w11_u) + (1.0f - w22_u) * w11_u;
    Bu.z = w22_u * w11_u;

    float den11_v = mv[my_v + 1] - mv[my_v];
    float w11_v = (std::abs(den11_v) > 1e-6f) ? (tv - mv[my_v]) / den11_v : 0.0f;
    float den12_v = mv[my_v + 1] - mv[my_v - 1];
    float w12_v = (std::abs(den12_v) > 1e-6f) ? (tv - mv[my_v - 1]) / den12_v : 0.0f;
    float den22_v = mv[my_v + 2] - mv[my_v];
    float w22_v = (std::abs(den22_v) > 1e-6f) ? (tv - mv[my_v]) / den22_v : 0.0f;

    Bv.x = (1.0f - w12_v) * (1.0f - w11_v);
    Bv.y = w12_v * (1.0f - w11_v) + (1.0f - w22_v) * w11_v;
    Bv.z = w22_v * w11_v;

    return {Bu, Bv};
}

glm::vec3 BSplineSurface::evaluateBiquadratic(int my_u, int my_v, glm::vec3 bu, glm::vec3 bv)
{
    glm::vec3 r(0.0f);
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 3; i++) {
            int controlPointIdx = (my_v - 2 + j) * n_u + (my_u - 2 + i);
            r += mc[controlPointIdx] * (bu[i] * bv[j]);
        }
    }
    return r;
}

void BSplineSurface::makeBiquadraticSurface(float h)
{
    float maxKnotU = mu[n_u];
    float maxKnotV = mv[n_v];

    int nu = static_cast<int>(maxKnotU / h) + 1;
    int nv = static_cast<int>(maxKnotV / h) + 1;

    mVertices.clear();
    mIndices.clear();

    float minY = 1e9f, maxY = -1e9f;

    for (int i = 0; i < nv; i++) {
        for (int j = 0; j < nu; j++) {
            float u = std::min(j * h, maxKnotU);
            float v = std::min(i * h, maxKnotV);

            int my_u = findKnotInterval(mu, d_u, n_u, u);
            int my_v = findKnotInterval(mv, d_v, n_v, v);

            auto koeff_par = B2(u, v, my_u, my_v);
            glm::vec3 p0 = evaluateBiquadratic(my_u, my_v, koeff_par.first, koeff_par.second);

            Vertex vertex{};
            vertex.position = p0;
            vertex.textureCoordinate = glm::vec2(static_cast<float>(j) / (nu - 1), static_cast<float>(i) / (nv - 1));

            minY = std::min(minY, p0.y);
            maxY = std::max(maxY, p0.y);

            mVertices.push_back(vertex);
        }
    }

    float heightRange = (maxY - minY > 1e-4f) ? (maxY - minY) : 1.0f;
    for (auto& vert : mVertices) {
        float t = (vert.position.y - minY) / heightRange;
        if (t < 0.5f) {
            float subT = t / 0.5f;
            vert.color = glm::mix(glm::vec3(0.15f, 0.55f, 0.15f), glm::vec3(0.55f, 0.40f, 0.25f), subT);
        } else {
            float subT = (t - 0.5f) / 0.5f;
            vert.color = glm::mix(glm::vec3(0.55f, 0.40f, 0.25f), glm::vec3(0.95f, 0.95f, 1.0f), subT);
        }

        // === COLOR THE FRICTION ZONE BLUE ===
        float distToZone = glm::distance(glm::vec2(vert.position.x, vert.position.z), mFrictionZoneCenter);
        if (distToZone <= mFrictionZoneRadius) {
            float blend = glm::clamp((mFrictionZoneRadius - distToZone) / (mFrictionZoneRadius * 0.25f), 0.0f, 1.0f);
            // Deep royal blue ring with a bright glowing blue center
            glm::vec3 zoneColor = (distToZone > mFrictionZoneRadius * 0.85f)
                                      ? glm::vec3(0.0f, 0.10f, 0.80f)
                                      : glm::vec3(0.0f, 0.45f, 1.00f);
            vert.color = glm::mix(vert.color, zoneColor, blend * 0.98f);
        }
    }

    for (int j = 0; j < nv - 1; j++) {
        for (int i = 0; i < nu - 1; i++) {
            uint32_t idx1 = j * nu + i;
            uint32_t idx2 = j * nu + (i + 1);
            uint32_t idx3 = (j + 1) * nu + (i + 1);
            uint32_t idx4 = (j + 1) * nu + i;

            mIndices.push_back(idx1);
            mIndices.push_back(idx2);
            mIndices.push_back(idx4);

            mIndices.push_back(idx2);
            mIndices.push_back(idx3);
            mIndices.push_back(idx4);
        }
    }
}