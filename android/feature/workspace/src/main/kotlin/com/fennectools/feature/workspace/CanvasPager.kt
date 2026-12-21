package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.animation.core.CubicBezierEasing
import androidx.compose.animation.core.animate
import androidx.compose.animation.core.tween
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.composed
import androidx.compose.ui.input.pointer.changedToUp
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.positionChange
import kotlinx.coroutines.launch

/**
 * 画布多页翻页容器状态（0.27.0）：连续页位 [position]=稳定页 [pageIndex]+过渡偏移
 * [offset]（页数单位，0=稳定）。渲染侧（WorkspaceScreen）按 position 的 floor/ceil
 * 相邻页 translateX 跟手；手势侧经 [dragTo] 实时更新、松手 [settle] 按位移阈值吸附
 * 邻页或回弹；页点直达走 [animateToPage]（动画滑过中间页后提交）。
 *
 * 边界：首页不能向左、末页不能向右（无回弹过Scroll效果，钳制即可）。
 */
internal class CanvasPagerState(initialPage: Int = 0) {

    /** 稳定页下标（吸附/提交后的当前页）。 */
    var pageIndex by mutableIntStateOf(initialPage)
        private set

    /** 相对稳定页的过渡偏移（页数单位；拖动/动画期间非 0，稳定时恒 0）。 */
    var offset by mutableFloatStateOf(0f)
        private set

    /** 连续页位（渲染层据此取 floor/ceil 相邻页与 translationX）。 */
    val position: Float get() = pageIndex + offset

    /** 重置到指定页（方案切换/页数收缩钳制路径；无动画）。 */
    fun resetTo(page: Int) {
        pageIndex = page
        offset = 0f
    }

    /** 拖动跟手：[targetOffset]=相对稳定页的页数偏移，按页数边界钳制（无过 Scroll）。 */
    fun dragTo(targetOffset: Float, pageCount: Int) {
        val min = -pageIndex.toFloat()
        val max = (pageCount - 1 - pageIndex).toFloat()
        offset = targetOffset.coerceIn(min, max)
    }

    /** 点按页点直达：动画滑动到 [target]（须在 0..pageCount-1 内）后提交为稳定页。 */
    suspend fun animateToPage(target: Int) {
        animate(
            initialValue = offset,
            targetValue = (target - pageIndex).toFloat(),
            animationSpec = PAGE_ANIM,
        ) { value, _ -> offset = value }
        pageIndex = target
        offset = 0f
    }

    /** 松手吸附：位移超 [SETTLE_THRESHOLD] 页宽吸附邻页（边界内），否则回弹当前页。 */
    suspend fun settle(pageCount: Int) {
        val target = when {
            offset <= -SETTLE_THRESHOLD && pageIndex > 0 -> pageIndex - 1
            offset >= SETTLE_THRESHOLD && pageIndex < pageCount - 1 -> pageIndex + 1
            else -> pageIndex
        }
        animateToPage(target)
    }

    companion object {
        /** 吸附/回弹判定阈值（占一页宽比例）。 */
        const val SETTLE_THRESHOLD = 0.35f

        /** 页位动画（240ms 标准减速曲线，与 Compose 常规容器观感一致）。 */
        private val PAGE_ANIM = tween<Float>(durationMillis = 240, easing = CubicBezierEasing(0.2f, 0f, 0f, 1f))
    }
}

/**
 * 画布背景横滑翻页手势（0.27.0）：down 命中 [excludedRects]（画布比例坐标矩形列表=
 * 当前页触摸板+可见组件）或 down 已被组件消费（combinedClickable 消费链，经验 #33）
 * 时立即让位（触摸板/滚轮/摇杆/点按手势零冲突）；否则跟踪横向拖动实时更新页位、
 * 消费事件，松手按位移阈值吸附/回弹。
 *
 * 陈旧闭包防护（经验 #51）：pageCount 与排除矩形经 rememberUpdatedState 刷新；
 * 画布尺寸纳入 pointerInput key（旋转重测量后重启手势协程）。
 */
internal fun Modifier.canvasPageDragGesture(
    state: CanvasPagerState,
    pageCount: Int,
    canvasW: Float,
    canvasH: Float,
    excludedRects: () -> List<LayoutRect>,
): Modifier = composed {
    val scope = rememberCoroutineScope()
    val latestPageCount by rememberUpdatedState(pageCount)
    val latestExcluded by rememberUpdatedState(excludedRects)
    val latestCanvasW by rememberUpdatedState(canvasW)
    val latestCanvasH by rememberUpdatedState(canvasH)
    val latestState by rememberUpdatedState(state)
    pointerInput(canvasW, canvasH) {
        awaitEachGesture {
            val down = awaitFirstDown(requireUnconsumed = false)
            // 组件已消费的按下（点按/手势组件入口）不参与翻页
            if (down.isConsumed) return@awaitEachGesture
            val w = latestCanvasW
            val fx = down.position.x / w
            val fy = down.position.y / latestCanvasH
            // 空白区命中测试：落在当前页触摸板/组件矩形上=让位
            val onSurface = latestExcluded().any { r ->
                fx >= r.x && fx <= r.x + r.w && fy >= r.y && fy <= r.y + r.h
            }
            if (onSurface) return@awaitEachGesture

            var totalX = 0f
            while (true) {
                val event = awaitPointerEvent()
                val change = event.changes.firstOrNull { it.id == down.id } ?: break
                if (change.changedToUp()) break
                totalX += change.positionChange().x
                change.consume()
                latestState.dragTo(-totalX / w, latestPageCount)
            }
            // 松手吸附/回弹在组合作用域执行（awaitEachGesture 受限挂起作用域不能调
            // 任意 suspend——经验 #5）
            scope.launch { latestState.settle(latestPageCount) }
        }
    }
}
