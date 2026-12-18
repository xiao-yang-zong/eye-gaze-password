#include "test_util.h"
#include "../src/PasswordGate.h"
#include "../src/Sha256.h"

#include <cstdio>
#include <fstream>
#include <sstream>

namespace {

void typePin(PasswordGate& g, const char* pin)
{
    for (const char* p = pin; *p; ++p) g.inputDigit(*p);
}

std::string readFile(const std::string& path)
{
    std::ifstream in(path);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

} // namespace

void runPasswordTests()
{
    TEST("sha256 标准测试向量（FIPS 180-4）");
    CHECK(sha256Hex("") ==
          "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256Hex("abc") ==
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(sha256Hex(std::string(1000, 'a')) ==
          "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");

    TEST("加盐：同一密码不同盐，哈希不同");
    std::string s1 = PasswordGate::makeSalt(), s2 = PasswordGate::makeSalt();
    CHECK(s1.size() == 32);
    CHECK(s1 != s2);
    CHECK(PasswordGate::hashPin("1234", s1) != PasswordGate::hashPin("1234", s2));
    CHECK(PasswordGate::hashPin("1234", s1) == PasswordGate::hashPin("1234", s1));

    const std::string path = "test_password.dat";
    std::remove(path.c_str());
    long long fakeNow = 1000000;
    auto clock = [&fakeNow] { return fakeNow; };

    TEST("首次运行：默认密码 1234，文件里没有明文");
    {
        PasswordGate g;
        g.setClock(clock);
        CHECK(g.load(path));
        CHECK(g.isDefaultPassword());
        std::string content = readFile(path);
        CHECK(content.find("hash=") != std::string::npos);
        CHECK(content.find("1234") == std::string::npos);
        typePin(g, "1234");
        CHECK(g.state() == PasswordGate::State::Granted);
    }

    TEST("输错 3 次锁定 30 秒，锁定期间忽略输入");
    {
        PasswordGate g;
        g.setClock(clock);
        g.load(path);
        typePin(g, "1111");
        CHECK(g.state() == PasswordGate::State::Wrong);
        g.clear();
        typePin(g, "2222");
        g.clear();
        typePin(g, "3333");
        CHECK(g.state() == PasswordGate::State::Locked);
        CHECK(g.lockRemaining() == PasswordGate::kLockSeconds);
        g.clear();                       // R 键不能解除锁定
        typePin(g, "1234");              // 锁定中输对也没用
        CHECK(g.state() == PasswordGate::State::Locked);
        CHECK(g.entered().empty());
    }

    TEST("重启程序绕不过锁定（锁定写在文件里）");
    {
        fakeNow += 10;
        PasswordGate g;
        g.setClock(clock);
        g.load(path);
        CHECK(g.state() == PasswordGate::State::Locked);
        CHECK(g.lockRemaining() == PasswordGate::kLockSeconds - 10);
    }

    TEST("锁定到期后可以正常解锁");
    {
        fakeNow += PasswordGate::kLockSeconds;
        PasswordGate g;
        g.setClock(clock);
        g.load(path);
        CHECK(g.state() == PasswordGate::State::Entering);
        typePin(g, "1234");
        CHECK(g.state() == PasswordGate::State::Granted);
    }

    TEST("修改密码：旧密码 → 新密码 → 确认，两次不一致要重输");
    {
        PasswordGate g;
        g.setClock(clock);
        g.load(path);
        g.beginChange();
        CHECK(g.stage() == PasswordGate::Stage::ChangeOld);
        typePin(g, "1234");
        CHECK(g.stage() == PasswordGate::Stage::ChangeNew);
        typePin(g, "5678");
        CHECK(g.stage() == PasswordGate::Stage::ChangeConfirm);
        typePin(g, "5679");              // 确认输错
        CHECK(g.stage() == PasswordGate::Stage::ChangeNew);
        typePin(g, "5678");
        typePin(g, "5678");
        CHECK(g.state() == PasswordGate::State::Changed);
        CHECK(!g.isDefaultPassword());
        CHECK(readFile(path).find("5678") == std::string::npos);
    }

    TEST("新密码生效、旧密码失效（重新读文件）");
    {
        PasswordGate g;
        g.setClock(clock);
        g.load(path);
        typePin(g, "1234");
        CHECK(g.state() == PasswordGate::State::Wrong);
        g.clear();
        typePin(g, "5678");
        CHECK(g.state() == PasswordGate::State::Granted);
        CHECK(g.failCount() == 0);       // 输对后失败计数清零
    }

    TEST("修改密码时旧密码输错也计入锁定");
    {
        PasswordGate g;
        g.setClock(clock);
        g.load(path);
        for (int i = 0; i < PasswordGate::kMaxFails; i++) {
            g.beginChange();
            typePin(g, "0000");
        }
        CHECK(g.state() == PasswordGate::State::Locked);
    }

    TEST("密码文件损坏时不放行，按首次使用重置");
    {
        std::ofstream(path, std::ios::trunc) << "garbage\n";
        PasswordGate g;
        g.setClock(clock);
        CHECK(g.load(path));
        CHECK(g.isDefaultPassword());
    }

    std::remove(path.c_str());
}
