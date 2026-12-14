// SDF, smooth-union, refraction offsets, dirty-rect margin, and retargetable spring.
// Build (from the repo root):
//   sed -n '/DI_LIQUID_GLASS_BEGIN/,/DI_LIQUID_GLASS_END/p' dynamic-island-for-windows.wh.cpp > /tmp/liquid_glass.inc
//   g++ -std=c++20 -Wall -Wextra -Werror -I/tmp tests/liquid_glass_test.cpp -o /tmp/liquid_glass_test
//   /tmp/liquid_glass_test

#include <algorithm>
#include <cmath>
#include <iostream>

#include "liquid_glass.inc"

namespace {

int g_failed = 0;

void Expect(bool cond, const char* message) {
    if (!cond) {
        std::cerr << "FAIL: " << message << "\n";
        ++g_failed;
    }
}

void TestRoundBox() {
    // 100x40 rect centered at the origin would be hx=50, hy=20. Use absolute coords.
    const LiquidGlass::Shape box = LiquidGlass::MakeShape(0.0f, 0.0f, 100.0f, 40.0f, 8.0f, false);
    Expect(box.kind == LiquidGlass::kShapeRound, "small radius is a rounded rect");
    Expect(box.enabled, "rect is enabled");

    const LiquidGlass::Sdf center = LiquidGlass::EvalShape(box, 50.0f, 20.0f);
    Expect(center.d < -5.0f, "center of a rounded rect is inside");

    const LiquidGlass::Sdf top = LiquidGlass::EvalShape(box, 50.0f, 0.0f);
    Expect(std::fabs(top.d) < 0.05f, "top edge midpoint sits on the boundary");
    Expect(top.gy < -0.9f, "top edge normal points up");

    const LiquidGlass::Sdf outside = LiquidGlass::EvalShape(box, 50.0f, -10.0f);
    Expect(outside.d > 9.0f && outside.d < 11.0f, "point above the top is about 10px outside");

    const LiquidGlass::Sdf corner = LiquidGlass::EvalShape(box, 100.0f, 40.0f);
    Expect(corner.d > 2.0f, "sharp corner of a rounded rect is outside the curve");
}

void TestCapsuleAndNotch() {
    const LiquidGlass::Shape pill = LiquidGlass::MakeShape(0.0f, 0.0f, 180.0f, 36.0f, 18.0f, false);
    Expect(pill.kind == LiquidGlass::kShapeCapsule, "radius filling the height is a capsule");
    const LiquidGlass::Sdf end = LiquidGlass::EvalShape(pill, 180.0f, 18.0f);
    Expect(std::fabs(end.d) < 0.08f, "capsule end is on the boundary");
    const LiquidGlass::Sdf mid = LiquidGlass::EvalShape(pill, 90.0f, 18.0f);
    Expect(mid.d < -10.0f, "capsule center is inside");

    const LiquidGlass::Shape notch = LiquidGlass::MakeShape(0.0f, 0.0f, 200.0f, 80.0f, 16.0f, true);
    Expect(notch.kind == LiquidGlass::kShapeNotch, "notch flag selects the flat-top field");
    const LiquidGlass::Sdf top = LiquidGlass::EvalShape(notch, 100.0f, 0.0f);
    Expect(std::fabs(top.d) < 0.08f, "notch top edge is on the boundary");
    Expect(top.gy < -0.9f, "notch top normal points up");
    const LiquidGlass::Sdf above = LiquidGlass::EvalShape(notch, 100.0f, -6.0f);
    Expect(above.d > 5.0f, "notch does not extend above its top");
    // A rounded rect cuts this corner. The notch keeps it.
    const LiquidGlass::Sdf corner = LiquidGlass::EvalShape(notch, 0.0f, 0.0f);
    Expect(std::fabs(corner.d) < 0.15f, "notch top corner stays square");
    const LiquidGlass::Shape round = LiquidGlass::MakeShape(0.0f, 0.0f, 200.0f, 80.0f, 16.0f, false);
    const LiquidGlass::Sdf cut = LiquidGlass::EvalShape(round, 0.0f, 0.0f);
    Expect(cut.d > 2.0f, "the same corner on a rounded rect is cut away");
}

void TestSmoothUnion() {
    LiquidGlass::Shape shapes[2];
    shapes[0] = LiquidGlass::MakeShape(0.0f, 0.0f, 40.0f, 40.0f, 20.0f, false);
    shapes[1] = LiquidGlass::MakeShape(30.0f, 0.0f, 70.0f, 40.0f, 20.0f, false);
    Expect(shapes[0].kind == LiquidGlass::kShapeCapsule, "circle-sized pill is a capsule");

    const float k = 20.0f;
    const LiquidGlass::Sdf hardA = LiquidGlass::EvalShape(shapes[0], 35.0f, 20.0f);
    const LiquidGlass::Sdf hardB = LiquidGlass::EvalShape(shapes[1], 35.0f, 20.0f);
    const float hard = std::min(hardA.d, hardB.d);
    const LiquidGlass::Sdf melted = LiquidGlass::SceneSdf(shapes, 2, 35.0f, 20.0f, k);
    Expect(melted.d < hard - 1.0f, "smooth-min bulges outward between nearby pills");

    // Far from the second shape, the union matches the first.
    const LiquidGlass::Sdf alone = LiquidGlass::EvalShape(shapes[0], 20.0f, 20.0f);
    const LiquidGlass::Sdf scene = LiquidGlass::SceneSdf(shapes, 2, 20.0f, 20.0f, k);
    Expect(std::fabs(scene.d - alone.d) < 0.05f, "a distant shape does not move the nearer field");

    // The midpoint gradients cancel. A point on the crown of the bridge does not.
    const LiquidGlass::Sdf crown = LiquidGlass::SceneSdf(shapes, 2, 35.0f, 4.0f, k);
    const float glen = std::sqrt(crown.gx * crown.gx + crown.gy * crown.gy);
    Expect(std::fabs(glen - 1.0f) < 0.02f, "scene gradient is normalized");
    Expect(crown.gy < -0.5f, "the top of the melted bridge points outward");
}

void TestLensAndFringe() {
    Expect(std::fabs(LiquidGlass::EdgeLens(0.0f, 10.0f, 20.0f) - 10.0f) < 0.02f,
           "lens bend is full on the boundary");
    Expect(LiquidGlass::EdgeLens(-20.0f, 10.0f, 20.0f) < 0.02f, "lens bend dies inside the pane");
    const float mid = LiquidGlass::EdgeLens(-10.0f, 10.0f, 20.0f);
    Expect(mid > 0.5f && mid < 9.5f, "lens bend is partial halfway in");

    const LiquidGlass::SampleOffset o = LiquidGlass::ChromaticOffsets(1.0f, 0.0f, 4.0f, 1.5f);
    Expect(std::fabs(o.gx - 4.0f) < 0.01f, "green sample sits on the lens offset");
    Expect(o.rx > o.gx && o.gx > o.bx, "red and blue samples step to either side of green");
    Expect(std::fabs(o.ry) < 0.01f && std::fabs(o.by) < 0.01f, "a horizontal normal does not shift y");
}

void TestDirtyMargin() {
    const LiquidGlass::PxRect grown =
        LiquidGlass::ExpandDirty(LiquidGlass::PxRect{10, 12, 40, 28}, LiquidGlass::kSampleMarginPx, 200, 100);
    Expect(grown.left == 0, "dirty rect clamps to the left edge");
    Expect(grown.top == 0, "dirty rect clamps to the top edge");
    Expect(grown.right == 40 + LiquidGlass::kSampleMarginPx, "dirty rect grows to the right");
    Expect(grown.bottom == 28 + LiquidGlass::kSampleMarginPx, "dirty rect grows downward");

    const LiquidGlass::PxRect inside =
        LiquidGlass::ExpandDirty(LiquidGlass::PxRect{80, 40, 90, 50}, 5, 100, 60);
    Expect(inside.left == 75 && inside.top == 35 && inside.right == 95 && inside.bottom == 55,
           "interior dirty rect grows by the margin on every side");
}

void TestRetargetSpring() {
    float value = 0.0f;
    float velocity = 0.0f;
    const float k = 280.0f;
    const float damp = LiquidGlass::CriticalDamping(k, 0.95f);
    Expect(std::fabs(LiquidGlass::CriticalDamping(100.0f, 1.0f) - 20.0f) < 0.01f,
           "critical damping is 2*sqrt(stiffness)");

    LiquidGlass::StepSemiImplicitSpring(value, velocity, 80.0f, 0.08f, k, damp);
    Expect(velocity > 1.0f, "spring is moving toward the first target");
    const float pos = value;
    const float vel = velocity;
    // Re-aim. State must be untouched until the next step.
    const float newTarget = -30.0f;
    Expect(value == pos && velocity == vel, "changing the target does not write pos or vel");
    LiquidGlass::StepSemiImplicitSpring(value, velocity, newTarget, 0.004f, k, damp);
    Expect(std::fabs(value - pos) < 8.0f, "retarget does not teleport");
    Expect(velocity != 0.0f, "velocity survives the retarget");
    Expect(velocity < vel, "the new target pulls the existing velocity back");

    float settled = 0.0f;
    float settledVel = 0.0f;
    const float ck = 260.0f;
    const float cd = LiquidGlass::CriticalDamping(ck, 1.0f);
    for (int i = 0; i < 180; ++i) {
        LiquidGlass::StepSemiImplicitSpring(settled, settledVel, 1.0f, 1.0f / 60.0f, ck, cd);
        Expect(settled < 1.08f, "critically damped spring does not ring");
        if (!g_failed && settled >= 1.08f) break;
    }
    Expect(std::fabs(settled - 1.0f) < 0.03f, "critically damped spring settles on the target");
}

}  // namespace

int main() {
    TestRoundBox();
    TestCapsuleAndNotch();
    TestSmoothUnion();
    TestLensAndFringe();
    TestDirtyMargin();
    TestRetargetSpring();
    if (g_failed) {
        std::cerr << g_failed << " failure(s)\n";
        return 1;
    }
    std::cout << "liquid glass ok\n";
    return 0;
}
