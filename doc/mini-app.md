# 小程序需求

## 2026-26-25

### 重构发送指令页面

- 在输入指令内容处预定义指令模板
  - id=1 时，表示echo类型的消息，设备需要将收到的msg原样返回
  - id=2 时，表示echo的响应
  - id=3 时，发送扫描本地Wi-Fi网络的消息
  - id=4 时，表示扫描本地Wi-Fi网络的响应

### 重构指令页面

修改uniapp显示逻辑
- 创建新页面，BLTDeviceChat，用于和蓝牙设备交互
- BLTDeviceChat页会包含，commandpanel
- 点击已连接设备，不再显示commandpanel
- 点击已连接设备，打开BLTDeviceChat页