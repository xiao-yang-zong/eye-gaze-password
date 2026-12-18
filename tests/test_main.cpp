// 单元测试入口：不依赖 OpenCV 和摄像头，CI 上自动运行。
// 运行：ctest --test-dir build --output-on-failure
#include "test_util.h"

int g_failures = 0;
int g_checks = 0;

void runPasswordTests();
void runCalibratorTests();

int main()
{
    runPasswordTests();
    runCalibratorTests();
    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
