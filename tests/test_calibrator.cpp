#include "test_util.h"
#include "../src/GazeCalibrator.h"

#include <cstdio>
#include <random>

namespace {

// 模拟一个人：看第 k 格时，原始视线落在 (cx, cy) 附近，带随机抖动。
// 故意让上下方向的移动幅度比左右小很多（真实眼睛也是这样），并整体偏移，
// 用来验证标定能适应“每个人不一样”。
Vec2f trueCenter(int k)
{
    int r = k / 3, c = k % 3;
    return Vec2f{0.10f + (c - 1) * 0.12f, -0.05f + (r - 1) * 0.04f};
}

// 用模拟时钟跑完一整轮标定，返回 feed 的最终结果
int runCalibration(GazeCalibrator& cal, std::mt19937& rng, float noise,
                   int skipCell = -1, double fps = 25.0)
{
    std::normal_distribution<float> n(0.f, noise);
    double t = 0;
    cal.start(t);
    int result = 0;
    while (result == 0 && t < 60) {
        t += 1.0 / fps;
        int k = cal.target();
        Vec2f g = trueCenter(k);
        g.x += n(rng); g.y += n(rng);
        bool valid = (k != skipCell);    // skipCell：模拟这一格眼睛一直没检到
        result = cal.feed(g, valid, t);
    }
    return result;
}

} // namespace

void runCalibratorTests()
{
    std::mt19937 rng(42);

    TEST("未标定时不做映射");
    {
        GazeCalibrator cal;
        int cell = -1;
        CHECK(!cal.ready());
        CHECK(!cal.mapToCell({0, 0}, cell));
    }

    TEST("完整九点标定：成功、自检正确率高");
    GazeCalibrator cal;
    CHECK(runCalibration(cal, rng, 0.006f) == 1);
    CHECK(cal.ready());
    CHECK(!cal.active());
    CHECK(cal.selfTestAccuracy() > 0.95f);
    std::printf("  self-test accuracy %.1f%%, separation %.2f\n",
                cal.selfTestAccuracy() * 100, cal.separation());

    TEST("标定后：每一格的真实位置都映射回正确格子");
    {
        int ok = 0;
        for (int k = 0; k < 9; k++) {
            int cell = -1;
            if (cal.mapToCell(trueCenter(k), cell) && cell == k) ok++;
        }
        CHECK(ok == 9);
    }

    TEST("上下幅度小也能分清（各轴归一化）：4/5/6 与 1/2/3 不混淆");
    {
        Vec2f g = trueCenter(4);
        g.y -= 0.015f;   // 往上偏了一点，但还没到第 1 行
        int cell = -1;
        CHECK(cal.mapToCell(g, cell) && cell == 4);
    }

    TEST("看向九宫格外很远处：不选格");
    {
        int cell = -1;
        CHECK(!cal.mapToCell({0.9f, 0.9f}, cell));
    }

    TEST("保存 / 读取标定文件");
    {
        const char* path = "test_calibration.txt";
        CHECK(cal.save(path));
        GazeCalibrator loaded;
        CHECK(loaded.load(path));
        CHECK(loaded.ready());
        int cell = -1;
        CHECK(loaded.mapToCell(trueCenter(8), cell) && cell == 8);
        std::remove(path);
        GazeCalibrator none;
        CHECK(!none.load("no_such_file.txt"));
    }

    TEST("某一格一直检测不到眼睛：标定失败，并说明是哪一格");
    {
        GazeCalibrator c2;
        CHECK(runCalibration(c2, rng, 0.006f, /*skipCell=*/3) == -1);
        CHECK(!c2.ready());
        CHECK(c2.lastError().find("cell 4") != std::string::npos);
    }

    TEST("重新标定失败时保留上一次的好结果");
    {
        GazeCalibrator c3;
        CHECK(runCalibration(c3, rng, 0.006f) == 1);
        CHECK(runCalibration(c3, rng, 0.006f, /*skipCell=*/0) == -1);
        CHECK(c3.ready());
        int cell = -1;
        CHECK(c3.mapToCell(trueCenter(2), cell) && cell == 2);
    }

    TEST("眼睛全程不动（一直看中间）：判为无效标定");
    {
        GazeCalibrator c4;
        std::normal_distribution<float> n(0.f, 0.0001f);
        double t = 0;
        c4.start(t);
        int r = 0;
        while (r == 0 && t < 60) {
            t += 0.04;
            r = c4.feed({0.1f + n(rng), 0.0f + n(rng)}, true, t);
        }
        CHECK(r == -1);
        CHECK(!c4.ready());
    }

    TEST("标定中途取消");
    {
        GazeCalibrator c5;
        c5.start(0);
        c5.feed({0, 0}, true, 1.0);
        c5.cancel();
        CHECK(!c5.active());
        CHECK(c5.target() == -1);
    }
}
