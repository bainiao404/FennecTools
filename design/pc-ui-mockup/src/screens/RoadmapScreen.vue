<script setup>
import MiIcon from '../components/MiIcon.vue'
import PageHeader from '../components/PageHeader.vue'

const ITEMS = [
  {
    icon: 'shield',
    color: '#ff3b30',
    title: 'PC Qt GA 闭环',
    tag: '阻断项',
    tone: 'danger',
    desc: '发布门禁还差四项，完成前不宣称 GA。',
    bullets: ['QtBluetooth 重连原生句柄增长', '8h 浸泡 / 24h fuzz', 'Authenticode 签名', 'Win11 干净机冒烟'],
    footer: 'm7-report §3',
  },
  {
    icon: 'gamepad',
    color: '#ff9f0a',
    title: 'HID 降级模式',
    tag: '可选',
    tone: 'warn',
    desc: '无 Agent 的 PC 上提供基础键鼠，演示/借用机器场景。',
    bullets: ['BluetoothHidDevice 复合描述符', '复用触摸板手势层', '与 RFCOMM 会话互斥'],
    footer: '任务继承 §8.2',
  },
  {
    icon: 'file-plus',
    color: '#3482ff',
    title: '诊断包导出',
    tag: '候选',
    tone: 'accent',
    desc: '把配置、版本与最近日志打成 ZIP，方便远程排障。',
    bullets: ['日志落盘（滚动上限）', '配置快照脱敏', '一键生成诊断 ZIP'],
    footer: 'M6 遗留',
  },
  {
    icon: 'moon',
    color: '#a66bff',
    title: '深色主题',
    tag: '后续',
    tone: '',
    desc: '本参考稿已提供令牌级深色主题，Qt 落地另排期。',
    bullets: ['MiTokens 语义色映射', '画布保持恒定深色', '跟随系统 / 手动切换'],
    footer: '设计参考',
  },
  {
    icon: 'clock',
    color: '#35c759',
    title: '历史持久化',
    tag: '候选',
    tone: '',
    desc: '文件/剪贴板历史目前仅进程内，重启即清空。',
    bullets: ['JSON 落盘 + 上限裁剪', '敏感内容不落盘', '历史检索/清空'],
    footer: 'M6 遗留',
  },
  {
    icon: 'router',
    color: '#00c2b2',
    title: '防火墙规则 UI',
    tag: '候选',
    tone: '',
    desc: 'Qt 版暂无规则管理，需手动放行 TCP 47821 / UDP 47820。',
    bullets: ['netsh 规则添加/移除', '管理员提权提示', '端口冲突检测'],
    footer: 'M3 遗留',
  },
]
</script>

<template>
  <div class="page-body">
    <PageHeader
      title="后续功能"
      subtitle="0.39.0 之后的候选能力与 GA 前必须闭合的工程项；优先级以 任务继承.md §8 为准。"
    >
      <template #actions>
        <button class="mi-btn mi-btn-ghost mi-btn-sm" type="button"><MiIcon name="external" :size="14" />查看任务清单</button>
      </template>
    </PageHeader>

    <div class="cards">
      <article v-for="item in ITEMS" :key="item.title" class="mi-card item">
        <div class="item-top">
          <div class="item-ic" :style="{ color: item.color }">
            <MiIcon :name="item.icon" :size="24" />
          </div>
          <span class="mi-tag" :class="item.tone">{{ item.tag }}</span>
        </div>
        <h3 class="item-title">{{ item.title }}</h3>
        <p class="item-desc">{{ item.desc }}</p>
        <ul class="bullets">
          <li v-for="b in item.bullets" :key="b"><span class="b-dot" :style="{ background: item.color }" />{{ b }}</li>
        </ul>
        <div class="item-foot">
          <span class="t-cap">{{ item.footer }}</span>
          <button class="mi-btn mi-btn-ghost mi-btn-sm" type="button">详情 <MiIcon name="chevron-right" :size="12" /></button>
        </div>
      </article>
    </div>

    <section class="mi-card note">
      <div class="note-ic"><MiIcon name="info" :size="18" /></div>
      <div>
        <div class="note-title">范围说明</div>
        <div class="note-text">
          本页是设计参考稿中的占位页，展示后续功能在 MIUI 视觉体系下的卡片化表达；
          实际实现以 <span class="t-mono">任务继承.md</span> §8 与 <span class="t-mono">pc/docs/m7-report.md</span> 为准。
        </div>
      </div>
    </section>
  </div>
</template>

<style scoped>
.cards {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 16px;
}
.item { padding: 17px; display: flex; flex-direction: column; }
.item-top { display: flex; align-items: flex-start; justify-content: space-between; margin-bottom: 13px; }
.item-ic {
  width: 40px;
  height: 40px;
  display: flex;
  align-items: center;
  justify-content: center;
}
.item-title { font-size: 15px; font-weight: 600; margin-bottom: 5px; }
.item-desc { font-size: 11.5px; color: var(--text-2); line-height: 1.55; min-height: 36px; }
.bullets { list-style: none; margin: 12px 0 14px; display: flex; flex-direction: column; gap: 7px; }
.bullets li { display: flex; align-items: flex-start; gap: 8px; font-size: 11.5px; color: var(--text-2); line-height: 1.45; }
.b-dot { width: 5px; height: 5px; border-radius: 50%; margin-top: 6px; flex: none; }
.item-foot {
  margin-top: auto;
  display: flex;
  align-items: center;
  justify-content: space-between;
  border-top: 1px solid var(--divider);
  padding-top: 10px;
}

.note {
  margin-top: 20px;
  display: flex;
  gap: 11px;
  padding: 15px;
  background: var(--accent-tint);
  box-shadow: none;
}
.note-ic { color: var(--accent); flex: none; }
.note-title { font-size: 12.5px; font-weight: 600; margin-bottom: 4px; }
.note-text { font-size: 11.5px; color: var(--text-2); line-height: 1.65; }

@media (max-width: 1100px) {
  .cards { grid-template-columns: repeat(2, minmax(0, 1fr)); }
}
@media (max-width: 760px) {
  .cards { grid-template-columns: 1fr; }
}
</style>