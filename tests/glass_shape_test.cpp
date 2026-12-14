// Geometry checks for the Liquid Glass continuous-corner outline.
// Build (from the repo root), after extracting the shape markers into /tmp/glass_shape.inc:
//   sed -n '/DI_GLASS_SHAPE_BEGIN/,/DI_GLASS_SHAPE_END/p' dynamic-island-for-windows.wh.cpp > /tmp/glass_shape.inc
//   g++ -std=c++20 -Wall -Wextra -Werror -I/tmp tests/glass_shape_test.cpp -o /tmp/glass_shape_test
//   /tmp/glass_shape_test

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

#include "glass_shape.inc"

namespace {

int g_failed = 0;

void Expect(bool cond, const char* message) {
    if (!cond) {
        std::cerr << "FAIL: " << message << "\n";
        ++g_failed;
    }
}

float Dist(GlassShape::Pt a, GlassShape::Pt b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

float MinDistTo(const std::vector<GlassShape::Pt>& pts, GlassShape::Pt p) {
    float best = 1.0e9f;
    for (const GlassShape::Pt& q : pts) {
        best = std::min(best, Dist(q, p));
    }
    return best;
}

void ExpectInside(const std::vector<GlassShape::Pt>& pts, float left, float top, float right, float bottom,
                  const char* message) {
    const float slack = 0.75f;
    for (const GlassShape::Pt& p : pts) {
        if (p.x < left - slack || p.y < top - slack || p.x > right + slack || p.y > bottom + slack) {
            Expect(false, message);
            return;
        }
    }
    Expect(true, message);
}

void TestCapsuleCollapsesToCircle() {
    // Radius already fills the short side, so smoothing must drop and the end is a quarter circle.
    const GlassShape::Corner k = GlassShape::MakeCorner(22.0f, GlassShape::kSmoothing, 22.0f);
    Expect(k.round, "capsule corner is round");
    Expect(std::fabs(k.p - 22.0f) < 0.05f, "capsule corner length is the radius");
    Expect(k.a < 0.05f && k.b < 0.05f, "capsule corner has no smoothing extension");
    Expect(std::fabs(k.arc - 22.0f) < 0.05f, "capsule arc section is a quarter circle");
}

void TestExpandedCornerIsContinuous() {
    const GlassShape::Corner k = GlassShape::MakeCorner(44.0f, GlassShape::kSmoothing, 80.0f);
    Expect(k.round, "expanded corner is round");
    Expect(k.p > 44.0f + 8.0f, "smoothing starts the curve before a circular corner would");
    Expect(k.a > 1.0f && k.b > 0.5f, "expanded corner has cubic handles");
    Expect(k.p < 80.0f + 0.05f, "corner stays inside the shorter-side budget");

    const GlassShape::Pt start{380.0f - k.p, 0.0f};
    const GlassShape::CornerPieces pc = GlassShape::DescribeCorner(start, 0, k);
    Expect(pc.live && pc.arcLive, "top-right corner has an arc");
    Expect(Dist(pc.end, GlassShape::Pt{380.0f, k.p}) < 0.08f, "top-right corner lands on the far edge");

    const GlassShape::Pt brStart{380.0f, 160.0f - k.p};
    const GlassShape::CornerPieces br = GlassShape::DescribeCorner(brStart, 1, k);
    Expect(Dist(br.end, GlassShape::Pt{380.0f - k.p, 160.0f}) < 0.08f, "bottom-right corner lands on the bottom edge");

    const GlassShape::Pt blStart{k.p, 160.0f};
    const GlassShape::CornerPieces bl = GlassShape::DescribeCorner(blStart, 2, k);
    Expect(Dist(bl.end, GlassShape::Pt{0.0f, 160.0f - k.p}) < 0.08f, "bottom-left corner lands on the left edge");

    const GlassShape::Pt tlStart{0.0f, k.p};
    const GlassShape::CornerPieces tl = GlassShape::DescribeCorner(tlStart, 3, k);
    Expect(Dist(tl.end, GlassShape::Pt{k.p, 0.0f}) < 0.08f, "top-left corner lands on the top edge");
}

void TestOutlineClosedAndInset() {
    const std::vector<GlassShape::Pt> pill = GlassShape::BuildOutline(0.0f, 0.0f, 380.0f, 160.0f, 44.0f, false);
    Expect(pill.size() >= 24, "expanded outline has enough samples to be smooth");
    Expect(Dist(pill.front(), pill.back()) < 1.5f, "expanded outline meets itself");
    ExpectInside(pill, 0.0f, 0.0f, 380.0f, 160.0f, "expanded outline stays inside the rect");
    // A continuous corner cuts the sharp corner. The curve must not pass through it.
    Expect(MinDistTo(pill, GlassShape::Pt{380.0f, 160.0f}) > 6.0f, "bottom-right sharp corner is cut");
    Expect(MinDistTo(pill, GlassShape::Pt{0.0f, 0.0f}) > 6.0f, "top-left sharp corner is cut");

    const std::vector<GlassShape::Pt> capsule = GlassShape::BuildOutline(10.0f, 4.0f, 210.0f, 48.0f, 22.0f, false);
    Expect(Dist(capsule.front(), capsule.back()) < 1.5f, "capsule outline meets itself");
    ExpectInside(capsule, 10.0f, 4.0f, 210.0f, 48.0f, "capsule outline stays inside the rect");
    // The semicircular end reaches the side at mid-height.
    Expect(MinDistTo(capsule, GlassShape::Pt{10.0f, 26.0f}) < 1.25f, "capsule end reaches the left side");
    Expect(MinDistTo(capsule, GlassShape::Pt{210.0f, 26.0f}) < 1.25f, "capsule end reaches the right side");

    const std::vector<GlassShape::Pt> notch = GlassShape::BuildOutline(0.0f, 0.0f, 280.0f, 120.0f, 16.0f, true);
    Expect(notch.size() >= 8, "notch outline exists");
    Expect(Dist(notch.front(), notch.back()) < 1.5f, "notch outline meets itself");
    ExpectInside(notch, 0.0f, 0.0f, 280.0f, 120.0f, "notch outline stays inside the rect");
    // The top is a single edge between the two upper corners, so it has no midpoint sample.
    Expect(MinDistTo(notch, GlassShape::Pt{0.0f, 0.0f}) < 0.2f, "notch top-left sits on the top edge");
    Expect(MinDistTo(notch, GlassShape::Pt{280.0f, 0.0f}) < 0.2f, "notch top-right sits on the top edge");
    bool risesAbove = false;
    for (const GlassShape::Pt& p : notch) {
        if (p.y < -0.2f) {
            risesAbove = true;
        }
    }
    Expect(!risesAbove, "notch does not rise above the top edge");
    Expect(MinDistTo(notch, GlassShape::Pt{280.0f, 120.0f}) > 3.0f, "notch bottom corner is rounded");
}

void TestSharpRect() {
    const std::vector<GlassShape::Pt> box = GlassShape::BuildOutline(0.0f, 0.0f, 40.0f, 20.0f, 0.0f, false);
    // Four corners, plus the repeated closing point.
    Expect(box.size() == 5, "zero radius is a rectangle");
    Expect(MinDistTo(box, GlassShape::Pt{0.0f, 0.0f}) < 0.1f, "rectangle includes its corner");
    Expect(MinDistTo(box, GlassShape::Pt{40.0f, 20.0f}) < 0.1f, "rectangle includes the far corner");
}

}  // namespace

int main() {
    TestCapsuleCollapsesToCircle();
    TestExpandedCornerIsContinuous();
    TestOutlineClosedAndInset();
    TestSharpRect();
    if (g_failed) {
        std::cerr << g_failed << " failure(s)\n";
        return 1;
    }
    std::cout << "glass shape ok\n";
    return 0;
}
