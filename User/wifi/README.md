# WiFi 模块分层

```
┌─────────────────────────────────────────┐
│  L4  app/          wifi_manager.c       │  调度：连网、何时对时/拉天气
│       wifi_manager.h  ← UI/main 只引用此文件
├─────────────────────────────────────────┤
│  L3  service/      wifi_time.c          │  业务：对时解析、时钟 tick
│                    wifi_weather.c       │  业务：Open-Meteo / AQI 解析
├─────────────────────────────────────────┤
│  L2  protocol/     wifi_http.c          │  HTTP 协议：请求/响应、body 提取
├─────────────────────────────────────────┤
│  L1  hal/          at_engine.c          │  AT 命令脚本
│                    bsp_esp8266.c        │  USART3 收发
├─────────────────────────────────────────┤
│  L0  wifi_types.h                       │  公共数据结构 (无逻辑)
└─────────────────────────────────────────┘
```

## 依赖规则

- **上层可调用下层，下层不得 include 上层**
- `hal/` 只依赖 `wifi_types.h` 与 STM32 库
- `protocol/` 依赖 `hal/`（TCP 由 ESP8266 AT 完成，本层管 HTTP 报文）
- `service/` 依赖 `protocol/`（取 HTTP body）与 `wifi_types.h`
- `app/` 依赖 `hal/` + `protocol/` + `service/`
- **工程其他部分**（`ui/`、`main.c`）只依赖 `wifi_manager.h`

## 改什么去哪

| 需求 | 文件 |
|------|------|
| 换 ESP8266 串口/复位 | `hal/bsp_esp8266.c` |
| 改 CWJAP 连接步骤 | `app/wifi_manager.c` + `hal/at_engine.c` |
| 改 HTTP 收发/chunk | `protocol/wifi_http.c` |
| 换对时源/解析 | `service/wifi_time.c` |
| 换天气 API/字段 | `service/wifi_weather.c` |
