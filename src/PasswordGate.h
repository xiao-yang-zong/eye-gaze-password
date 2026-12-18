#pragma once
#include <functional>
#include <string>

// 【任务5 + 改进 E5】密码输入与安全
// 原 demo：密码 "1234" 明文写死在代码里，只做内存比对。
// 改进后：
//   1. 密码不再明文保存：文件里只存 随机盐 + 加盐哈希（SHA-256，迭代 10000 次）
//   2. 连续输错 3 次锁定 30 秒；锁定状态写进文件，重启程序也绕不过去
//   3. 支持修改密码：先验证旧密码 → 输入新密码 → 再输一遍确认
// 本类不依赖 OpenCV，方便单元测试和移植到手机端。
class PasswordGate {
public:
    static const int kLen = 4;          // 固定 4 位密码
    static const int kMaxFails = 3;     // 连续输错几次锁定
    static const int kLockSeconds = 30; // 锁定时长
    static const int kHashRounds = 10000;

    enum class State {
        Entering,   // 正在输入
        Granted,    // 解锁成功
        Wrong,      // 密码错误（按 R 重输）
        Locked,     // 锁定中
        Changed,    // 修改密码成功
    };
    enum class Stage {
        Unlock,         // 普通解锁
        ChangeOld,      // 修改密码：验证旧密码
        ChangeNew,      // 修改密码：输入新密码
        ChangeConfirm,  // 修改密码：确认新密码
    };

    // 读取密码文件；文件不存在时用默认密码 1234 初始化并保存（提示用户修改）
    bool load(const std::string& path);

    // 追加一位数字（'0'~'9'），满 4 位自动处理
    void inputDigit(char d);
    // 清空输入并回到普通解锁（锁定状态不会被清除）
    void clear();
    // 进入“修改密码”流程
    void beginChange();

    State state() const;
    Stage stage() const { return stage_; }
    const std::string& entered() const { return buf_; }
    bool isDefaultPassword() const { return isDefault_; }
    int failCount() const { return fails_; }
    int lockRemaining() const;      // 剩余锁定秒数，未锁定为 0
    std::string message() const;    // 给状态栏显示的英文提示

    // 测试用：替换时钟（返回 Unix 秒）
    void setClock(std::function<long long()> now) { now_ = std::move(now); }

    // 工具函数（公开以便测试）
    static std::string hashPin(const std::string& pin, const std::string& salt);
    static std::string makeSalt();

private:
    bool save() const;
    bool verify(const std::string& pin) const;
    void setPassword(const std::string& pin);
    void registerFailure();

    std::string path_;
    std::string salt_;
    std::string hash_;
    bool isDefault_ = false;
    int fails_ = 0;
    long long lockUntil_ = 0;

    std::string buf_;
    std::string pendingNew_;
    State state_ = State::Entering;
    Stage stage_ = Stage::Unlock;
    std::string note_;   // 额外提示（如“两次输入不一致”）

    std::function<long long()> now_;
    long long now() const;
};
