#include "GazeCalibrator.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

void GazeCalibrator::start(double now)
{
    active_ = true;
    cur_ = 0;
    pointStart_ = now;
    error_.clear();
    for (auto& s : samples_) s.clear();
}

void GazeCalibrator::cancel()
{
    active_ = false;
    for (auto& s : samples_) s.clear();
}

bool GazeCalibrator::settling(double now) const
{
    return active_ && (now - pointStart_) < settleSec;
}

float GazeCalibrator::progress(double now) const
{
    if (!active_) return 0.f;
    float p = (float)((now - pointStart_) / (settleSec + collectSec));
    return std::min(1.f, std::max(0.f, p));
}

int GazeCalibrator::feed(const Vec2f& g, bool valid, double now)
{
    if (!active_) return 0;
    double t = now - pointStart_;
    if (t >= settleSec && valid) samples_[cur_].push_back(g);
    if (t < settleSec + collectSec) return 0;

    // 当前点采样结束
    if ((int)samples_[cur_].size() < minSamples) {
        std::ostringstream os;
        os << "cell " << (cur_ + 1) << ": eyes not detected (" << samples_[cur_].size()
           << " frames)";
        error_ = os.str();
        cancel();
        return -1;
    }
    if (++cur_ < kPoints) {
        pointStart_ = now;
        return 0;
    }
    active_ = false;
    return finish() ? 1 : -1;
}

float GazeCalibrator::dist(const Vec2f& a, const Vec2f& b) const
{
    float dx = (a.x - b.x) / scale_.x, dy = (a.y - b.y) / scale_.y;
    return std::sqrt(dx * dx + dy * dy);
}

void GazeCalibrator::updateScale()
{
    // 各轴尺度 = 9 个中心在该轴上的标准差：上下方向瞳孔移动通常比左右小，
    // 不归一化的话“最近”会被左右方向主导
    float mx = 0, my = 0;
    for (auto& c : centers_) { mx += c.x; my += c.y; }
    mx /= kPoints; my /= kPoints;
    float vx = 0, vy = 0;
    for (auto& c : centers_) { vx += (c.x - mx) * (c.x - mx); vy += (c.y - my) * (c.y - my); }
    scale_.x = std::max(1e-4f, std::sqrt(vx / kPoints));
    scale_.y = std::max(1e-4f, std::sqrt(vy / kPoints));

    minCenterDist_ = 1e9f;
    for (int i = 0; i < kPoints; i++)
        for (int j = i + 1; j < kPoints; j++)
            minCenterDist_ = std::min(minCenterDist_, dist(centers_[i], centers_[j]));
}

bool GazeCalibrator::finish()
{
    // 先在临时变量里算，失败时保留旧标定
    Vec2f oldCenters[kPoints];
    std::copy(centers_, centers_ + kPoints, oldCenters);
    Vec2f oldScale = scale_;
    float oldMin = minCenterDist_;

    for (int i = 0; i < kPoints; i++) {
        Vec2f m;
        for (auto& s : samples_[i]) { m.x += s.x; m.y += s.y; }
        m.x /= samples_[i].size(); m.y /= samples_[i].size();
        centers_[i] = m;
    }
    updateScale();

    // 视线几乎没变化（比如一直盯着中间），这次标定没有意义
    if (scale_.x <= 1e-3f || scale_.y <= 1e-3f || minCenterDist_ < 1e-3f) {
        error_ = "gaze hardly moved between cells";
        std::copy(oldCenters, oldCenters + kPoints, centers_);
        scale_ = oldScale; minCenterDist_ = oldMin;
        return false;
    }

    // 自检：把采到的每一帧按“最近中心”重新分类，看有多少分对
    int total = 0, correct = 0;
    float spread = 0.f;
    for (int i = 0; i < kPoints; i++) {
        for (auto& s : samples_[i]) {
            int best = 0;
            float bd = 1e9f;
            for (int k = 0; k < kPoints; k++) {
                float d = dist(s, centers_[k]);
                if (d < bd) { bd = d; best = k; }
            }
            correct += (best == i);
            spread += dist(s, centers_[i]);
            total++;
        }
    }
    accuracy_ = total ? (float)correct / total : 0.f;
    float avgSpread = total ? spread / total : 0.f;
    separation_ = avgSpread > 1e-6f ? minCenterDist_ / avgSpread : 99.f;
    ready_ = true;
    for (auto& s : samples_) s.clear();
    return true;
}

bool GazeCalibrator::mapToCell(const Vec2f& g, int& cell) const
{
    if (!ready_) return false;
    float bd = 1e9f;
    int best = -1;
    for (int k = 0; k < kPoints; k++) {
        float d = dist(g, centers_[k]);
        if (d < bd) { bd = d; best = k; }
    }
    // 离最近的标定点比“两格间距”还远：多半是看向了九宫格外面
    if (bd > minCenterDist_) return false;
    cell = best;
    return true;
}

void GazeCalibrator::setCenters(const Vec2f centers[kPoints])
{
    std::copy(centers, centers + kPoints, centers_);
    updateScale();
    ready_ = true;
}

bool GazeCalibrator::save(const std::string& path) const
{
    if (!ready_) return false;
    std::ofstream out(path, std::ios::trunc);
    if (!out) return false;
    out << "EGP-CALIB 1\n";
    for (auto& c : centers_) out << c.x << " " << c.y << "\n";
    out << "accuracy " << accuracy_ << "\n";
    out << "separation " << separation_ << "\n";
    return (bool)out;
}

bool GazeCalibrator::load(const std::string& path)
{
    std::ifstream in(path);
    std::string magic;
    int ver = 0;
    if (!(in >> magic >> ver) || magic != "EGP-CALIB" || ver != 1) return false;
    Vec2f c[kPoints];
    for (auto& v : c)
        if (!(in >> v.x >> v.y)) return false;
    std::string key;
    float acc = 0, sep = 0;
    if (in >> key >> acc && key == "accuracy") accuracy_ = acc;
    if (in >> key >> sep && key == "separation") separation_ = sep;
    setCenters(c);
    return minCenterDist_ > 1e-3f ? true : (ready_ = false);
}
