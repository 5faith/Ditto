Status: resolved
Completed: 2026-12-16 — 跨平台 TCP Socket、消息协议、`SyncServer`/`syncSendClip`/`syncSendFile`、默认关闭的配置与 UI 开关已实现并通过回环测试
Type: task
Blocked by: 02, 04

# 局域网共享（GlobalClips）与文件收发（FR-12）

## 背景

现有局域网共享基于 Winsock2、客户端/服务端 Socket 与好友配置（`GlobalClips`、`Server`、`Client`、`FriendDetails`、`FileSend`/`FileRecieve` 等）。跨平台需封装 Socket 层并处理各平台权限/防火墙差异；首期是否纳入由 issues/01（Q6）确认。

## 范围

- `ISocket`/`INetwork` 跨平台封装（Winsock / POSIX socket），替换直接 Winsock2 依赖。
- GlobalClips 功能移植：好友配置、客户端/服务端连接、剪贴板记录同步、状态与提示。
- 文件收发功能移植（`FileSend`/`FileRecieve` 等）。
- 平台适配：端口/防火墙权限提示、macOS 网络权限、Linux 防火墙与监听绑定；默认关闭，需用户显式开启与配置。
- 与历史存储（issues/04）联动，保证同步记录正确入库。

## 验收标准

- 三平台在相同局域网内可完成好友连接与剪贴板记录同步（受测试环境限制时提供明确测试说明）。
- 文件收发在至少两个平台之间验证可用。
- 功能默认关闭；开启、权限与错误状态有明确 UI 提示。
- 若 issues/01 决定不纳入首期，本工单标记为延后并记录理由。
