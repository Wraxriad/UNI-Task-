#pragma once
#include <vector>
#include <string>
#include <utility>
#include <glm/glm.hpp>
#include "mesh.h"

class BSplineSurface
{
private:
    int n_u = 30; // Number of control points along X (adjustable)
    int n_v = 30; // Number of control points along Z (adjustable)
    int d_u = 2;  // Degree 2 (quadratic)
    int d_v = 2;  // Degree 2 (quadratic)

    std::vector<float> mu;      // Knot vector u
    std::vector<float> mv;      // Knot vector v
    std::vector<glm::vec3> mc;  // Control points from Castle_2_Points.txt

    std::vector<Vertex> mVertices;
    std::vector<uint32_t> mIndices;

    void initKnotVectors();
    int findKnotInterval(const std::vector<float>& knots, int degree, int numControlPoints, float t);

    // Listing 12.4: B-spline basis function coefficients
    std::pair<glm::vec3, glm::vec3> B2(float tu, float tv, int my_u, int my_v);

    // Listing 12.5: Sum of basis function weights * control points
    glm::vec3 evaluateBiquadratic(int my_u, int my_v, glm::vec3 bu, glm::vec3 bv);

    // Listing 12.3: Grid evaluation and triangulation
    void makeBiquadraticSurface(float h = 0.05f);

public:
    // Loads Castle_2_Points.txt into control points mc and builds the smooth surface
    BSplineSurface(const std::string& pointsFileName, int controlPointsU = 30, int controlPointsV = 30, float stepH = 0.05f);

    const std::vector<Vertex>& getVertices() const { return mVertices; }
    const std::vector<uint32_t>& getIndices() const { return mIndices; }
};