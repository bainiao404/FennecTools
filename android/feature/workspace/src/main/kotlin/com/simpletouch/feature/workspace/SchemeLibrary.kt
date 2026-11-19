package com.simpletouch.feature.workspace

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue

/**
 * 方案库状态与生命周期（0.18.0 自 app SettingsStore 迁入 workspace）：方案库/激活方案/
 * 编辑草稿的状态机——切方案、进/退编辑态、保存/放弃/另存为、新建/重命名/删除与全部
 * 上限保护规则。纯状态类（无 Android 依赖，Compose 状态在 JVM 单测可用），
 * 持久化由持有方（app SettingsStore）经 [onPersist] 回调接线，本类不落盘。
 *
 * - 「默认」([DefaultSchemes.DEFAULT_SCHEME_ID]) 不可删、方案库至少保留 1 个、
 *   删除当前激活方案回落「默认」
 * - [draftScheme] 仅内存：编辑态=非 null（画布实时预览），保存/取消后归位
 * - 所有写路径经 [WorkspaceGeometry.normalizeScheme] 规整（名称截断/几何钳制/去重）
 */
class SchemeLibrary(
    initialSchemes: List<LayoutScheme> = DefaultSchemes.createDefaults(),
    initialActiveId: Long = DefaultSchemes.DEFAULT_SCHEME_ID,
    private val onPersist: () -> Unit = {},
) {

    /** 方案库（已规整：名称截断/几何钳制/去重）。 */
    var schemes by mutableStateOf(initialSchemes)
        private set

    var activeSchemeId by mutableStateOf(initialActiveId)
        private set

    /** 编辑草稿（内存态）；null=非编辑态。 */
    var draftScheme by mutableStateOf<LayoutScheme?>(null)
        private set

    /** 当前生效方案：编辑态返回草稿（画布实时预览），否则激活方案；兜底首方案。 */
    val activeScheme: LayoutScheme
        get() = draftScheme
            ?: schemes.firstOrNull { it.id == activeSchemeId }
            ?: schemes.first()

    /** 整体替换库内容（加载/恢复出厂路径；不触发 persist——由调用方统筹）。 */
    fun replaceState(schemes: List<LayoutScheme>, activeId: Long) {
        this.schemes = schemes
        this.activeSchemeId = schemes.firstOrNull { it.id == activeId }?.id
            ?: DefaultSchemes.DEFAULT_SCHEME_ID
        draftScheme = null
    }

    /** 切换激活方案（方案须存在）。编辑态禁止切换（保存/取消后再切）。@return 是否实际切换。 */
    fun selectScheme(id: Long): Boolean {
        if (draftScheme != null) return false
        if (schemes.none { it.id == id }) return false
        activeSchemeId = id
        onPersist()
        return true
    }

    /** 进入编辑态：草稿=当前激活方案的副本。 */
    fun startEdit() {
        if (draftScheme == null) draftScheme = activeScheme
    }

    /** 更新草稿（画布拖动/滑杆/形状/增删组件实时预览）；统一规整钳制。 */
    fun updateDraft(scheme: LayoutScheme) {
        if (draftScheme == null) return
        draftScheme = WorkspaceGeometry.normalizeScheme(scheme)
    }

    /** 保存草稿：写回方案库并激活；仍处编辑态布局变化时需重新 startEdit。 */
    fun saveDraft() {
        val draft = draftScheme ?: return
        val normalized = WorkspaceGeometry.normalizeScheme(draft)
        schemes = upsertInList(schemes, normalized)
        activeSchemeId = normalized.id
        draftScheme = null
        onPersist()
    }

    /** 草稿另存为新方案（复制+改名+新 id）：到 [WorkspaceGeometry.MAX_SCHEMES] 上限返回 false。 */
    fun saveDraftAsNew(name: String): Boolean {
        val draft = draftScheme ?: return false
        if (schemes.size >= WorkspaceGeometry.MAX_SCHEMES) return false
        val copy = WorkspaceGeometry.normalizeScheme(
            draft.copy(id = newSchemeId(), name = name)
        )
        schemes = schemes + copy
        activeSchemeId = copy.id
        draftScheme = null
        onPersist()
        return true
    }

    /** 放弃编辑：丢弃草稿。 */
    fun discardDraft() {
        draftScheme = null
    }

    /** 新建方案（空白模板或复制几何，由调用方组装）；到上限返回 false。 */
    fun addScheme(scheme: LayoutScheme): Boolean {
        if (schemes.size >= WorkspaceGeometry.MAX_SCHEMES) return false
        val normalized = WorkspaceGeometry.normalizeScheme(
            scheme.copy(id = newSchemeId())
        )
        schemes = schemes + normalized
        activeSchemeId = normalized.id
        onPersist()
        return true
    }

    fun renameScheme(id: Long, name: String) {
        schemes = schemes.map { if (it.id == id) it.copy(name = name) else it }
        onPersist()
    }

    /**
     * 删除方案：「默认」(id=1) 不可删；仅剩 1 个不可删；删除当前激活方案回落「默认」。
     * @return 是否实际删除。
     */
    fun deleteScheme(id: Long): Boolean {
        if (id == DefaultSchemes.DEFAULT_SCHEME_ID) return false
        if (schemes.size <= 1) return false
        if (schemes.none { it.id == id }) return false
        schemes = schemes.filterNot { it.id == id }
        if (activeSchemeId == id) activeSchemeId = DefaultSchemes.DEFAULT_SCHEME_ID
        onPersist()
        return true
    }

    /** 新方案 id：时间戳，与现有方案冲突时递增。 */
    private fun newSchemeId(): Long {
        var id = System.currentTimeMillis()
        while (schemes.any { it.id == id } || id == DefaultSchemes.DEFAULT_SCHEME_ID) id++
        return id
    }

    private fun upsertInList(list: List<LayoutScheme>, scheme: LayoutScheme): List<LayoutScheme> =
        if (list.any { it.id == scheme.id }) list.map { if (it.id == scheme.id) scheme else it }
        else list + scheme
}
