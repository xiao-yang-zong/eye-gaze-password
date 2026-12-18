#include "PasswordGate.h"
#include "Sha256.h"

#include <chrono>
#include <fstream>
#include <random>
#include <sstream>

namespace {

const char* kDefaultPin = "1234";

// 逐字节比较全部内容，耗时与“第几位不同”无关，避免计时攻击
bool constantTimeEqual(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); i++) diff |= (unsigned char)(a[i] ^ b[i]);
    return diff == 0;
}

bool isHex(const std::string& s, size_t len)
{
    if (s.size() != len) return false;
    for (char c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

} // namespace

long long PasswordGate::now() const
{
    if (now_) return now_();
    using namespace std::chrono;
    return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}

std::string PasswordGate::makeSalt()
{
    std::random_device rd;
    static const char* hex = "0123456789abcdef";
    std::string s;
    for (int i = 0; i < 16; i++) {          // 16 字节随机盐 → 32 个十六进制字符
        unsigned v = rd() & 0xff;
        s.push_back(hex[v >> 4]);
        s.push_back(hex[v & 0xf]);
    }
    return s;
}

std::string PasswordGate::hashPin(const std::string& pin, const std::string& salt)
{
    // 加盐：相同密码在不同电脑上哈希不同；迭代：让暴力尝试每次都更慢
    std::string h = sha256Hex(salt + pin);
    for (int i = 1; i < kHashRounds; i++) h = sha256Hex(h + salt);
    return h;
}

bool PasswordGate::load(const std::string& path)
{
    path_ = path;
    std::ifstream in(path);
    if (in) {
        std::string line, salt, hash;
        int fails = 0, isDefault = 0;
        long long lockUntil = 0;
        while (std::getline(in, line)) {
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq), v = line.substr(eq + 1);
            if (k == "salt") salt = v;
            else if (k == "hash") hash = v;
            else if (k == "fails") fails = std::atoi(v.c_str());
            else if (k == "lock_until") lockUntil = std::atoll(v.c_str());
            else if (k == "default") isDefault = std::atoi(v.c_str());
        }
        if (isHex(salt, 32) && isHex(hash, 64)) {
            salt_ = salt; hash_ = hash;
            fails_ = fails; lockUntil_ = lockUntil;
            isDefault_ = isDefault != 0;
            return true;
        }
        // 文件损坏：不静默放行，按首次使用重新初始化
    }
    setPassword(kDefaultPin);
    isDefault_ = true;
    return save();
}

bool PasswordGate::save() const
{
    if (path_.empty()) return true;   // 测试中可不落盘
    std::ofstream out(path_, std::ios::trunc);
    if (!out) return false;
    out << "# EyeGazePassword 密码文件：只存加盐哈希，不存明文\n"
        << "salt=" << salt_ << "\n"
        << "hash=" << hash_ << "\n"
        << "fails=" << fails_ << "\n"
        << "lock_until=" << lockUntil_ << "\n"
        << "default=" << (isDefault_ ? 1 : 0) << "\n";
    return (bool)out;
}

void PasswordGate::setPassword(const std::string& pin)
{
    salt_ = makeSalt();
    hash_ = hashPin(pin, salt_);
    isDefault_ = false;
}

bool PasswordGate::verify(const std::string& pin) const
{
    return constantTimeEqual(hashPin(pin, salt_), hash_);
}

int PasswordGate::lockRemaining() const
{
    long long left = lockUntil_ - now();
    return left > 0 ? (int)left : 0;
}

PasswordGate::State PasswordGate::state() const
{
    if (lockRemaining() > 0) return State::Locked;
    if (state_ == State::Locked) return State::Entering;   // 锁定已到期
    return state_;
}

void PasswordGate::registerFailure()
{
    if (++fails_ >= kMaxFails) {
        fails_ = 0;
        lockUntil_ = now() + kLockSeconds;
    }
    save();
}

void PasswordGate::inputDigit(char d)
{
    if (d < '0' || d > '9') return;
    if (lockRemaining() > 0) return;          // 锁定中，忽略输入
    if (state_ == State::Granted || state_ == State::Wrong || state_ == State::Changed)
        return;                               // 已有结果，先 clear()
    if (state_ == State::Locked) state_ = State::Entering;   // 锁定刚结束
    note_.clear();
    buf_.push_back(d);
    if (buf_.size() < (size_t)kLen) return;

    std::string pin = buf_;
    buf_.clear();
    switch (stage_) {
    case Stage::Unlock:
        if (verify(pin)) {
            fails_ = 0;
            save();
            state_ = State::Granted;
        } else {
            registerFailure();
            state_ = lockRemaining() > 0 ? State::Locked : State::Wrong;
        }
        break;
    case Stage::ChangeOld:
        if (verify(pin)) {
            fails_ = 0;
            save();
            stage_ = Stage::ChangeNew;
        } else {
            // 旧密码输错同样计入失败次数，防止借“修改密码”绕过锁定
            registerFailure();
            stage_ = Stage::Unlock;
            state_ = lockRemaining() > 0 ? State::Locked : State::Wrong;
        }
        break;
    case Stage::ChangeNew:
        pendingNew_ = pin;
        stage_ = Stage::ChangeConfirm;
        break;
    case Stage::ChangeConfirm:
        if (pin == pendingNew_) {
            setPassword(pin);
            save();
            stage_ = Stage::Unlock;
            state_ = State::Changed;
        } else {
            note_ = "not match";
            stage_ = Stage::ChangeNew;
        }
        pendingNew_.clear();
        break;
    }
}

void PasswordGate::clear()
{
    buf_.clear();
    pendingNew_.clear();
    note_.clear();
    stage_ = Stage::Unlock;
    state_ = State::Entering;
}

void PasswordGate::beginChange()
{
    if (lockRemaining() > 0) return;
    clear();
    stage_ = Stage::ChangeOld;
}

std::string PasswordGate::message() const
{
    std::ostringstream os;
    switch (state()) {
    case State::Locked:
        os << "LOCKED " << lockRemaining() << "s (too many wrong PINs)";
        return os.str();
    case State::Granted: return ">> ACCESS GRANTED";
    case State::Changed: return ">> PIN changed and saved";
    case State::Wrong:
        os << ">> WRONG PIN, " << (kMaxFails - fails_) << " tries left (R=retry)";
        return os.str();
    case State::Entering: break;
    }
    switch (stage_) {
    case Stage::ChangeOld:     return "Change PIN: enter CURRENT PIN";
    case Stage::ChangeNew:
        return note_.empty() ? "Change PIN: enter NEW PIN"
                             : "Not match! enter NEW PIN again";
    case Stage::ChangeConfirm: return "Change PIN: enter NEW PIN again";
    case Stage::Unlock: break;
    }
    return isDefault_ ? "Enter PIN (default 1234, P=change)" : "Enter PIN";
}
