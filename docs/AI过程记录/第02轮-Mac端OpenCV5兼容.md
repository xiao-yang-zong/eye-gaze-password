# 第 02 轮：Mac 端 OpenCV 5 兼容（2026-12-14）

## 1. 我对 AI 说了什么
- 同意 AI 的修复思路：“按你说的来”。

## 2. AI 的方案 / 回答要点
- 现象：推送后自动编译 Windows 通过、macOS 失败，报错 `no type named 'CascadeClassifier' in namespace 'cv'`。
- 原因：Homebrew 装的是 OpenCV 5.1，人脸/人眼检测用的 Haar 级联分类器 `cv::CascadeClassifier` 在 OpenCV 5 里被移到扩展模块 `xobjdetect`（依据：报错日志 + OpenCV 源码中该类的位置）；Windows 端用的是 OpenCV 4，不受影响。
- 备选方案对比：
  - A. Mac 改装旧版 opencv@4：和同学版本一致，但要再下载一遍大依赖。
  - B. 代码里按版本号判断，OpenCV 5 时多引入 `opencv2/xobjdetect.hpp`：改动 3 行，两个版本都能编。
- 采纳 B。同时 CMakeLists.txt 改为链接全部模块，并在缺少 xobjdetect 时给出明确报错。
- 安装过程踩坑：Homebrew 下载依赖时网络中断、下载文件被锁，重试了三次才装好 OpenCV 5.1。

## 3. 我作为码主的判断与改进要求
- （待补：为什么同意方案 B；对“两端版本不一致”有没有顾虑）

## 4. 结果
- Mac 本机编译通过，用 `data/test.avi` 跑通整个流程（级联文件加载、视频读取、主循环），无崩溃。
- 注意：test.avi 只是 3 秒的文字画面，没有人脸，人脸/人眼检测效果还要用摄像头实测。
- 提交号：见本轮提交；自动编译结果：见 GitHub Actions。

## 5. 遗留问题 → 下一轮
- Mac 摄像头实测：人脸框、眼睛框、九宫格选中是否正常。
- 同学在 Windows 上测原版并提第一条 Issue。
- 自动编译的 macOS 任务因 GitHub 机器资源不足排队 15 分钟后被取消（非代码问题）。2026-12-17 码主决定：去掉 GitHub 上的 macOS 自动编译，Mac 端以本机编译为准，只保留 Windows 自动编译。
- 编译警告：main.cpp 中 `smoothR/smoothC` 变量未使用（原 demo 遗留，暂不处理）。
