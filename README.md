# 程控 DC-DC 电源（PID 控制）

基于 STM32F103C8 的程控直流降压电源固件，采用 INA226 功率监测芯片作为反馈，TIM3 PWM 控制输出，OLED 实时显示电压/电流/功率。

## 硬件平台

| 项目 | 说明 |
|------|------|
| **主控芯片** | STM32F103C8（Cortex-M3, 64KB Flash, 20KB RAM） |
| **功率监测** | TI INA226（I2C 接口） |
| **显示屏** | 0.96 寸 128×32 OLED（SSD1306, I2C 接口） |
| **输出控制** | PWM → TIM3_CH1（PA6） |
| **输入采样** | ADC1_CH2（PA2） |
| **按键** | PA0 / PA8 / PA11（3 个轻触按键） |
| **系统时钟** | 48 MHz（HSE 8 MHz → PLL） |

## 功能特性

- **电压/电流/功率实时测量**：通过 INA226 精确读取输出电压、电流和功率
- **目标电压设定**：按键调节目标电压，步进控制，带 OLED 实时反馈
- **输出开关控制**：一键开启/关闭 PWM 输出
- **双页面 OLED 显示**：
  - 主页面：输入电压 Vin、输出电压 Vout、输出电流 Iout、输出功率 Pout
  - 设定页面：目标电压值设定
- **简单控制算法**：基于死区的比较器 + 粗调/细调步进电压调节

## 项目结构

```
dcdc_pid/
├── User/                   # 应用层代码
│   ├── main.c              # 主循环、控制算法、UI 逻辑
│   ├── stm32f10x_it.c/h    # 中断服务函数
│   └── stm32f10x_conf.h    # 外设库配置头文件
├── HARDWARE/               # 板级硬件驱动
│   ├── INA226.c/h          # INA226 功率监测芯片驱动（GPIO 模拟 I2C）
│   ├── oled.c/h            # SSD1306 OLED 显示驱动（GPIO 模拟 I2C）
│   ├── oledfont.h          # ASCII / 中文字库
│   └── bmp.h               # 位图资源
├── Start/                  # CMSIS 启动文件 & 系统时钟
│   ├── startup_stm32f10x_md.s   # 启动汇编（Medium Density）
│   ├── system_stm32f10x.c/h     # 时钟配置（48 MHz）
│   └── core_cm3.c/h             # Cortex-M3 CMSIS
├── Library/                # STM32 标准外设库 V3.5.0
│   └── stm32f10x_*.c/h     # GPIO, TIM, ADC, RCC, EXTI, I2C 等
├── HARDWARE/               # 板级驱动
├── 程控DCDC.pdf            # 设计文档
└── Project.uvprojx         # Keil uVision 工程文件
```

> **注意**：`Objects/` 和 `Listings/` 目录为 Keil 编译产物，已加入 `.gitignore`。克隆后首次编译会自动生成。

## 开发环境

| 工具 | 版本 |
|------|------|
| **IDE** | Keil MDK-ARM uVision |
| **编译器** | ARM Compiler 5.06 update 7 |
| **DFP 包** | Keil.STM32F1xx_DFP.2.4.1 |
| **标准外设库** | STM32F10x Standard Peripheral Library V3.5.0 |

## 快速开始

### 1. 克隆仓库

```bash
git clone https://github.com/你的用户名/dcdc_pid.git
cd dcdc_pid
```

### 2. 打开工程

用 Keil uVision 打开 `Project.uvprojx`，选择 Target 1。

### 3. 编译烧录

- 点击 **Build (F7)** 编译工程
- 通过 ST-Link / J-Link 连接 STM32F103C8 目标板
- 点击 **Download (F8)** 烧录固件

### 4. 上电使用

- 上电后 OLED 默认显示主页面（Vin / Vout / Iout / Pout）
- 按下 **PA0** 按键进入目标电压设定页面
- 按下 **PA8** / **PA11** 调整目标电压（升高/降低）
- 再次按下 **PA0** 返回主页面

## 硬件连接

| 引脚 | 功能 | 说明 |
|------|------|------|
| PA0 | KEY1 | 模式切换按键 |
| PA2 | ADC_IN2 | 输入电压采样 |
| PA3 | OUTPUT_EN | 输出使能控制 |
| PA6 | TIM3_CH1 | PWM 输出 |
| PA8 | KEY2 | 电压+按键 |
| PA11 | KEY3 | 电压-按键 |
| PB3 | INA226_SCL | INA226 I2C 时钟线 |
| PB4 | INA226_SDA | INA226 I2C 数据线 |
| PB6 | OLED_SCL | OLED I2C 时钟线 |
| PB7 | OLED_SDA | OLED I2C 数据线 |

## 控制算法说明

`VoltageControl_Update()` 实现了一种基于死区的步进控制策略：

1. 比较目标电压与实际输出电压
2. 若误差超出死区（死区阈值），按 **粗调步长** 快速逼近目标
3. 若误差在死区范围内，按 **细调步长** 微调
4. 达到目标后保持当前 PWM 占空比

> 虽是"PID"命名，当前版本采用简化后的比较器 + 步进控制。欢迎提交 PR 加入完整 PID 算法。

## 注意事项

- INA226 和 OLED 均采用 **GPIO 模拟 I2C**，与硬件 I2C 外设无冲突
- INA226 校准值（0x0800）基于实际采样电阻计算，更换电阻后需重新校准
- PWM 频率和滤波参数需配合后级 LC 滤波电路调整
- 使用前请在 `system_stm32f10x.c` 中确认时钟配置与硬件晶振一致

## License

MIT License

## 贡献

欢迎提交 Issue 和 Pull Request。PR 请描述改动的硬件行为、列出受影响文件，并附带硬件验证结果（如 OLED 读数截图）。
