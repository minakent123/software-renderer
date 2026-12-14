#include "core/SoftwareRenderer.h"

#include <algorithm>
#include <cmath>
#include <stdint.h>
#include <utility>

#include "core/Surface.h"
#include "core/Vertex3.h"

namespace core {
namespace {

struct Point
{
    int x;
    int y;
};

struct Color
{
    double r;
    double g;
    double b;
};

struct Vertex
{
    Point position;
    double depth;
    Color color;
};

struct EdgeSample
{
    double x;
    double depth;
    Color color;
};

struct Triangle3
{
    Vertex3 a;
    Vertex3 b;
    Vertex3 c;
};

constexpr float ProjectionNearZ = 0.1F;
constexpr float ProjectionFarZ = 10.0F;

uint32_t PackRgba8(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8U) | (static_cast<uint32_t>(b) << 16U) |
           (static_cast<uint32_t>(a) << 24U);
}

int Abs(int value)
{
    return value < 0 ? -value : value;
}

uint8_t ToByte(double value)
{
    return static_cast<uint8_t>(std::clamp(std::round(value), 0.0, 255.0));
}

uint32_t PackColor(const Color& color)
{
    return PackRgba8(ToByte(color.r), ToByte(color.g), ToByte(color.b), 255);
}

double LerpValue(double a, double b, double t)
{
    return a + (b - a) * t;
}

float ToDepth(double depth)
{
    return static_cast<float>(std::clamp(depth, 0.0, 1.0));
}

Triangle3 TranslateTriangle3(const Triangle3& triangle, const Vector3& translation)
{
    return {
        Translate(triangle.a, translation),
        Translate(triangle.b, translation),
        Translate(triangle.c, translation),
    };
}

Vector3 RotateAroundY(const Vector3& position, float angleRadians)
{
    const float cosine = std::cos(angleRadians);
    const float sine = std::sin(angleRadians);

    return {
        position.x * cosine - position.z * sine,
        position.y,
        position.x * sine + position.z * cosine,
    };
}

Vertex3 RotateAroundY(const Vertex3& vertex, float angleRadians)
{
    return {
        RotateAroundY(vertex.position, angleRadians),
        vertex.r,
        vertex.g,
        vertex.b,
    };
}

Triangle3 RotateAroundY(const Triangle3& triangle, float angleRadians)
{
    return {
        RotateAroundY(triangle.a, angleRadians),
        RotateAroundY(triangle.b, angleRadians),
        RotateAroundY(triangle.c, angleRadians),
    };
}

Vertex3 TransformToViewSpace(const Vertex3& vertex, const Vector3& cameraPosition)
{
    return {
        Subtract(vertex.position, cameraPosition),
        vertex.r,
        vertex.g,
        vertex.b,
    };
}

Triangle3 TransformToViewSpace(const Triangle3& triangle, const Vector3& cameraPosition)
{
    return {
        TransformToViewSpace(triangle.a, cameraPosition),
        TransformToViewSpace(triangle.b, cameraPosition),
        TransformToViewSpace(triangle.c, cameraPosition),
    };
}

Vector3 GetFaceNormal(const Triangle3& triangle)
{
    const Vector3 edgeAB = Subtract(triangle.b.position, triangle.a.position);
    const Vector3 edgeAC = Subtract(triangle.c.position, triangle.a.position);
    return Cross(edgeAB, edgeAC);
}

bool IsFacingCamera(const Vector3& faceNormal)
{
    constexpr Vector3 viewForward = {0.0F, 0.0F, 1.0F};
    return Dot(faceNormal, viewForward) < 0.0F;
}

Color LerpColor(const Color& a, const Color& b, double t)
{
    return {
        LerpValue(a.r, b.r, t),
        LerpValue(a.g, b.g, t),
        LerpValue(a.b, b.b, t),
    };
}

Color ScaleColor(const Color& color, double scale)
{
    return {
        color.r * scale,
        color.g * scale,
        color.b * scale,
    };
}

void ScaleVertexColor(Vertex& vertex, double scale)
{
    vertex.color = ScaleColor(vertex.color, scale);
}

Color ToColor(const Vertex3& vertex)
{
    return {
        static_cast<double>(vertex.r),
        static_cast<double>(vertex.g),
        static_cast<double>(vertex.b),
    };
}

bool TryProjectVertexToScreen(const Vertex3& vertex, int width, int height, Vertex& projectedVertex)
{
    if (vertex.position.z <= ProjectionNearZ) {
        return false;
    }

    const float inverseZ = 1.0F / vertex.position.z;
    const float normalizedX = vertex.position.x * inverseZ;
    const float normalizedY = vertex.position.y * inverseZ;

    const float screenX = (normalizedX * 0.5F + 0.5F) * static_cast<float>(width);
    const float screenY = (0.5F - normalizedY * 0.5F) * static_cast<float>(height);
    const float depth = (vertex.position.z - ProjectionNearZ) / (ProjectionFarZ - ProjectionNearZ);

    projectedVertex = {
        {static_cast<int>(std::round(screenX)), static_cast<int>(std::round(screenY))},
        static_cast<double>(std::clamp(depth, 0.0F, 1.0F)),
        ToColor(vertex),
    };
    return true;
}

bool TryProjectTriangleToScreen(const Triangle3& triangle, int width, int height, Vertex& a, Vertex& b, Vertex& c)
{
    return TryProjectVertexToScreen(triangle.a, width, height, a) &&
           TryProjectVertexToScreen(triangle.b, width, height, b) &&
           TryProjectVertexToScreen(triangle.c, width, height, c);
}

void SortVerticesByY(Vertex& v0, Vertex& v1, Vertex& v2)
{
    if (v1.position.y < v0.position.y || (v1.position.y == v0.position.y && v1.position.x < v0.position.x)) {
        std::swap(v0, v1);
    }

    if (v2.position.y < v1.position.y || (v2.position.y == v1.position.y && v2.position.x < v1.position.x)) {
        std::swap(v1, v2);
    }

    if (v1.position.y < v0.position.y || (v1.position.y == v0.position.y && v1.position.x < v0.position.x)) {
        std::swap(v0, v1);
    }
}

void DrawLine(Surface& target, int x0, int y0, int x1, int y1, uint32_t color)
{
    const int deltaX = Abs(x1 - x0);
    const int deltaY = Abs(y1 - y0);
    const int stepX = x0 < x1 ? 1 : -1;
    const int stepY = y0 < y1 ? 1 : -1;

    int error = deltaX - deltaY;

    while (true) {
        target.PutPixel(x0, y0, color);

        if (x0 == x1 && y0 == y1) {
            break;
        }

        const int doubledError = error * 2;
        if (doubledError > -deltaY) {
            error -= deltaY;
            x0 += stepX;
        }

        if (doubledError < deltaX) {
            error += deltaX;
            y0 += stepY;
        }
    }
}

void DrawHorizontalSpanInterpolated(
    Surface& target,
    int x0,
    int x1,
    int y,
    EdgeSample leftSample,
    EdgeSample rightSample)
{
    if (x1 < x0) {
        std::swap(x0, x1);
        std::swap(leftSample, rightSample);
    }

    const double deltaX = rightSample.x - leftSample.x;
    if (deltaX == 0.0) {
        for (int x = x0; x <= x1; ++x) {
            target.PutPixel(x, y, PackColor(leftSample.color), ToDepth(leftSample.depth));
        }
        return;
    }

    for (int x = x0; x <= x1; ++x) {
        const double sampleX = static_cast<double>(x) + 0.5;
        const double t = std::clamp((sampleX - leftSample.x) / deltaX, 0.0, 1.0);
        const Color color = LerpColor(leftSample.color, rightSample.color, t);
        const double depth = LerpValue(leftSample.depth, rightSample.depth, t);
        target.PutPixel(x, y, PackColor(color), ToDepth(depth));
    }
}

bool IsScanlineInEdgeRange(int y, const Vertex& a, const Vertex& b)
{
    if (a.position.y == b.position.y) {
        return false;
    }

    const int minY = a.position.y < b.position.y ? a.position.y : b.position.y;
    const int maxY = a.position.y < b.position.y ? b.position.y : a.position.y;
    return y >= minY && y < maxY;
}

EdgeSample GetEdgeSample(const Vertex& a, const Vertex& b, int y)
{
    const double scanlineY = static_cast<double>(y) + 0.5;
    const double deltaY = static_cast<double>(b.position.y - a.position.y);
    const double t = (scanlineY - static_cast<double>(a.position.y)) / deltaY;

    return {
        static_cast<double>(a.position.x) + t * static_cast<double>(b.position.x - a.position.x),
        LerpValue(a.depth, b.depth, t),
        LerpColor(a.color, b.color, t),
    };
}

void FillTriangle(Surface& target, Vertex v0, Vertex v1, Vertex v2)
{
    SortVerticesByY(v0, v1, v2);

    if (v0.position.y == v2.position.y) {
        return;
    }

    for (int y = v0.position.y; y < v2.position.y; ++y) {
        EdgeSample intersections[2] = {};
        int intersectionCount = 0;

        if (IsScanlineInEdgeRange(y, v0, v1)) {
            intersections[intersectionCount++] = GetEdgeSample(v0, v1, y);
        }

        if (IsScanlineInEdgeRange(y, v1, v2)) {
            intersections[intersectionCount++] = GetEdgeSample(v1, v2, y);
        }

        if (IsScanlineInEdgeRange(y, v0, v2)) {
            intersections[intersectionCount++] = GetEdgeSample(v0, v2, y);
        }

        if (intersectionCount != 2) {
            continue;
        }

        const EdgeSample leftSample = intersections[0].x < intersections[1].x ? intersections[0] : intersections[1];
        const EdgeSample rightSample = intersections[0].x < intersections[1].x ? intersections[1] : intersections[0];
        const int startX = static_cast<int>(std::ceil(leftSample.x - 0.5));
        const int endX = static_cast<int>(std::floor(rightSample.x - 0.5));

        if (startX <= endX) {
            DrawHorizontalSpanInterpolated(target, startX, endX, y, leftSample, rightSample);
        }
    }
}

void DrawTriangleOutline(Surface& target, const Vertex& a, const Vertex& b, const Vertex& c, uint32_t color)
{
    DrawLine(target, a.position.x, a.position.y, b.position.x, b.position.y, color);
    DrawLine(target, b.position.x, b.position.y, c.position.x, c.position.y, color);
    DrawLine(target, c.position.x, c.position.y, a.position.x, a.position.y, color);
}

void DrawTriangle3(
    Surface& target,
    const Triangle3& localTriangle,
    const Vector3& worldTranslation,
    float rotationAngleRadians,
    const Vector3& cameraPosition)
{
    const Triangle3 rotatedTriangle = RotateAroundY(localTriangle, rotationAngleRadians);
    const Triangle3 worldTriangle = TranslateTriangle3(rotatedTriangle, worldTranslation);
    const Triangle3 viewTriangle = TransformToViewSpace(worldTriangle, cameraPosition);

    Vertex projectedA = {};
    Vertex projectedB = {};
    Vertex projectedC = {};
    if (!TryProjectTriangleToScreen(viewTriangle, target.GetWidth(), target.GetHeight(), projectedA, projectedB, projectedC)) {
        return;
    }

    const Vector3 faceNormal = GetFaceNormal(viewTriangle);
    const bool isFacingCamera = IsFacingCamera(faceNormal);
    if (!isFacingCamera) {
        constexpr double backFaceBrightness = 0.25;
        ScaleVertexColor(projectedA, backFaceBrightness);
        ScaleVertexColor(projectedB, backFaceBrightness);
        ScaleVertexColor(projectedC, backFaceBrightness);
    }

    const uint32_t outlineColor = isFacingCamera ? PackRgba8(255, 245, 220, 255) : PackRgba8(72, 96, 156, 255);
    FillTriangle(target, projectedA, projectedB, projectedC);
    DrawTriangleOutline(target, projectedA, projectedB, projectedC, outlineColor);
}

}  // namespace

void SoftwareRenderer::Render(Surface& target, double timeSeconds) const
{
    target.ClearColor(PackRgba8(24, 28, 40, 255));
    target.ClearDepth(1.0F);

    if (target.GetWidth() <= 0 || target.GetHeight() <= 0) {
        return;
    }

    const Triangle3 nearTriangle = {
        {{-0.40F, -0.45F, 0.0F}, 255.0F, 96.0F, 120.0F},
        {{-0.55F, 0.40F, 0.0F}, 255.0F, 210.0F, 90.0F},
        {{0.45F, 0.20F, 0.0F}, 120.0F, 240.0F, 255.0F},
    };

    const Triangle3 farTriangle = {
        {{-0.65F, -0.50F, 0.0F}, 90.0F, 220.0F, 150.0F},
        {{-0.15F, 0.55F, 0.0F}, 130.0F, 170.0F, 255.0F},
        {{0.65F, -0.25F, 0.0F}, 255.0F, 190.0F, 80.0F},
    };

    const float rotationAngleRadians = static_cast<float>(timeSeconds);
    const Vector3 cameraPosition = {0.0F, 0.0F, 0.0F};

    DrawTriangle3(target, nearTriangle, {0.10F, -0.10F, 1.75F}, rotationAngleRadians, cameraPosition);
    DrawTriangle3(target, farTriangle, {0.12F, -0.05F, 2.45F}, rotationAngleRadians, cameraPosition);
}

}  // namespace core
