#pragma once
#include <vector>
#include <string>
#include <utility>
#include <glm/glm.hpp>
#include "mesh.h"

class BSplineSurface
{
private:
    int n_u = 30;
    int n_v = 30;
    int d_u = 2;
    int d_v = 2;

    std::vector<float> mu;
    std::vector<float> mv;
    std::vector<glm::vec3> mc;

    std::vector<Vertex> mVertices;
    std::vector<uint32_t> mIndices;

    void initKnotVectors();
    int findKnotInterval(const std::vector<float>& knots, int degree, int numControlPoints, float t);


    std::pair<glm::vec3, glm::vec3> B2(float tu, float tv, int my_u, int my_v);


    glm::vec3 evaluateBiquadratic(int my_u, int my_v, glm::vec3 bu, glm::vec3 bv);


    void makeBiquadraticSurface(float h = 0.05f);

    glm::vec2 mFrictionZoneCenter{0.0f};
    float mFrictionZoneRadius{0.0f};

public:
    BSplineSurface(const std::string& pointsFileName, int controlPointsU = 30, int controlPointsV = 30, float stepH = 0.05f);

    const std::vector<Vertex>& getVertices() const { return mVertices; }
    const std::vector<uint32_t>& getIndices() const { return mIndices; }

    glm::vec2 getFrictionZoneCenter() const { return mFrictionZoneCenter; }
    float getFrictionZoneRadius() const { return mFrictionZoneRadius; }
};