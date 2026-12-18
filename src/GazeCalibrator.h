#pragma once
#include <string>
#include <vector>

// 【改进 E1】九点视线标定
// 原 demo：只有“自动量程”（用历史极值把视线拉伸到 ±1）+ 写死的分界线 0.35，
//          每个人眼睛形状、坐姿、摄像头位置不同，边缘格子常常够不着。
// 改进后：让用户依次注视 9 个格子，记录每格的原始视线均值（“这个人看这格时
//          瞳孔在哪”），之后用“离哪个记录点最近”来判断看的是哪一格（最近质心查表）。
//          结果存文件，下次启动自动读取。
// 本类不依赖 OpenCV，方便单元测试。
struct Vec2f {
    float x = 0.f, y = 0.f;
};

class GazeCalibrator {
public:
    static const int kPoints = 9;   // 3x3，下标 0~8 对应数字 1~9
    double settleSec = 0.8;         // 每个点：先给眼睛移过去的时间（这段不采样）
    double collectSec = 1.5;        // 再采样这么久
    int minSamples = 8;             // 每个点至少要有这么多有效帧

    // 开始标定（会清掉本次采样，旧标定在新标定成功前一直保留）
    void start(double now);
    void cancel();

    // 每帧调用：g 为原始视线，valid 表示这一帧检测到了瞳孔
    // 返回 0=进行中  1=全部完成且成功  -1=失败（原因见 lastError）
    int feed(const Vec2f& g, bool valid, double now);

    bool active() const { return active_; }
    bool ready() const { return ready_; }
    int target() const { return active_ ? cur_ : -1; }   // 当前要注视的格子 0~8
    bool settling(double now) const;                     // 是否还在“移动眼睛”阶段
    float progress(double now) const;                    // 当前点进度 0~1

    // 用标定结果把视线映射到格子 0~8；离所有点都太远时返回 false
    bool mapToCell(const Vec2f& g, int& cell) const;

    // 标定质量（写报告用）
    float selfTestAccuracy() const { return accuracy_; } // 采样点自检正确率 0~1
    float separation() const { return separation_; }     // 最近两格间距 / 平均抖动
    const std::string& lastError() const { return error_; }

    bool save(const std::string& path) const;
    bool load(const std::string& path);

    // 测试用：直接给定 9 个中心
    void setCenters(const Vec2f centers[kPoints]);

private:
    bool finish();
    void updateScale();
    float dist(const Vec2f& a, const Vec2f& b) const;   // 按各轴尺度归一化后的距离

    bool active_ = false, ready_ = false;
    int cur_ = 0;
    double pointStart_ = 0;
    std::vector<Vec2f> samples_[kPoints];

    Vec2f centers_[kPoints];
    Vec2f scale_{1.f, 1.f};      // 各轴归一化尺度（9 个中心的标准差）
    float minCenterDist_ = 0.f;  // 归一化后最近两中心的距离
    float accuracy_ = 0.f, separation_ = 0.f;
    std::string error_;
};
