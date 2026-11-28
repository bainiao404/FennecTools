# -*- coding: utf-8 -*-
"""修复 任务继承.md §1 状态段被 bash 反引号命令替换损坏的 0.23.0 描述。"""
import io

P = r'D:/Project/SimpleTouch/任务继承.md'
text = io.open(P, encoding='utf-8').read()

# 当前（损坏）的 0.23.0 段——从锚点到「下一步 M5」
start = text.find('**0.23.0 双端：摇杆组件轴映射——虚拟手柄左摇杆**')
end_anchor = '**下一步 M5（可选）：HID 降级模式**（见 §8）。'
end = text.find(end_anchor, start)
assert start != -1 and end != -1, 'anchors not found'

broken = text[start:end]
print('broken segment length:', len(broken))

good = (
    '**0.23.0 双端：摇杆组件轴映射——虚拟手柄左摇杆**（协议 v1.5 additive；0.22.0 批准设计第二阶段）——'
    '`GAMEPAD_AXIS(0x26) [x:s16][y:s16]` **状态帧**（XInput sThumbLX/LY 同语义，上推 y 正）+ caps bit8=0x100'
    '（同条件动态置位）；`JoystickOutput`（keys|gamepadAxis 二选互斥）+ `JoystickConfig.output` + 纯函数 `joystickAxis`'
    '（死区连续重映射防边缘跳变+斜推满=分量 32767/√2≈23170+y 取负对齐 XInput）+ `RfcommChannel` 16ms 合并循环扩'
    '**轴值最新槽位**（仅保留最新+同值跳过 ≤62.5 帧/s+多摇杆并发安全）+ 属性面板输出模式 FilterChip 二选行'
    '（轴 chip 缺 bit8 禁用+绑定行互斥隐藏）+ PC `ViGEmGamepad.Axis`（SetAxisValue LeftThumbX/Y+最后轴值跟踪）'
    '+ ReleaseAll 补轴复位 + 吞吐日志「轴 N 帧/s」；验证：JVM 231（+14）+ PC 85/85（+4）+ 真机 androidTest **127/127**'
    '（workspace 94 含 7 新例）、E2E——**HELLO caps=0x1ff**、推上 sThumbLY 峰值 25901（理论 26147 吻合）、'
    '斜推 LX/LY≈22595（理论 22594 精确吻合）、死区内零轴帧（同值跳过=零冗余设计行为证据）、**按住中杀 App 120ms 轴复位**、'
    '轴 7-8 帧/s 限频实证、触摸板 6 move/s（详见 0.23.0 附录与经验 #53⑤⑥）。'
)

io.open(P, 'w', encoding='utf-8', newline='\n').write(text[:start] + good + text[end:])
print('fixed ok')
