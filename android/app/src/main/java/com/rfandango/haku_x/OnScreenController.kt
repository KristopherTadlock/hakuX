package com.rfandango.haku_x

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.DashPathEffect
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.RenderNode
import android.os.Build
import android.os.SystemClock
import android.util.AttributeSet
import android.view.MotionEvent
import android.view.ViewConfiguration
import android.view.View
import androidx.annotation.RequiresApi
import com.rfandango.haku_x.overlay.ControlId
import com.rfandango.haku_x.overlay.ControlKind
import com.rfandango.haku_x.overlay.ControlPainter
import com.rfandango.haku_x.overlay.ControlSpec
import com.rfandango.haku_x.overlay.NativePad
import com.rfandango.haku_x.overlay.OverlayLayout
import com.rfandango.haku_x.overlay.OverlayStore
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.roundToInt

/**
 * The on-screen controller, drawn like the original Xbox controller, each
 * control where and as large as the user put it (OverlayStore).
 *
 * Where the controls are, what each finger presses, the swipe up and editing
 * are the core's (native/app/touch_pad.c), shared with Linux: this view hands
 * it the touches and draws what it says.
 */
class OnScreenController @JvmOverloads constructor(
  context: Context,
  attrs: AttributeSet? = null,
  defStyleAttr: Int = 0,
) : View(context, attrs, defStyleAttr) {

  /** The jewel was tapped, or the swipe up from the lower screen. */
  var onMenuButtonTapped: (() -> Unit)? = null
  /** Editing: the selected control changed (null: none). */
  var onSelectionChanged: ((ControlId?) -> Unit)? = null
  /** Editing: a size, visibility or the opacity changed. */
  var onLayoutChanged: (() -> Unit)? = null
  /**
   * Playing: whether the controls may redraw now, wanted since the given
   * uptime (ms); else they look as they did a while longer, the input already
   * sent (OverlayPacer). Null: at once.
   */
  var drawGate: ((Long) -> Boolean)? = null

  private val painter = ControlPainter()
  private var layout: OverlayLayout? = null
  private val density = resources.displayMetrics.density
  private val touchSlop = ViewConfiguration.get(context).scaledTouchSlop.toFloat()

  /* What the core says each control looks like (NativePad.look). */
  private val looked = FloatArray(ControlId.entries.size * NativePad.VALUES)
  private val pressedNow = BooleanArray(ControlId.entries.size)
  private val offNow = BooleanArray(ControlId.entries.size)
  private val stickPos = Array(2) { FloatArray(2) }
  private var dpadBits = 0

  /** Only the jewel shows (a gamepad is attached, or the user hid the controls). */
  var minimal = false
    set(value) {
      if (field != value) {
        field = value
        setMode()
      }
    }

  /** Minimal, not even the jewel (a gamepad is attached): the swipe up and back open the menu. */
  var jewelHidden = false
    set(value) {
      if (field != value) {
        field = value
        setMode()
      }
    }

  /** Editing the layout instead of playing: touches move and size the controls. */
  var editing = false
    set(value) {
      if (field == value) return
      field = value
      val had = selectedControl()
      setMode()
      if (had != selectedControl()) onSelectionChanged?.invoke(selectedControl())
      invalidate()
    }

  private val editPaint = Paint(Paint.ANTI_ALIAS_FLAG)
  private val dash = DashPathEffect(floatArrayOf(10f * density, 6f * density), 0f)
  private val box = RectF()

  init {
    setBackgroundColor(Color.TRANSPARENT)
  }

  private fun setMode() {
    NativePad.mode(minimal, jewelHidden, editing)
    sync()
    invalidate()
  }

  /* The controls as the core has them now. */
  private fun sync() {
    val l = layout ?: return
    NativePad.look(looked)
    for (id in ControlId.entries) {
      val at = id.ordinal * NativePad.VALUES
      val s = l[id]
      s.cx = looked[at]
      s.cy = looked[at + 1]
      s.radius = looked[at + 2]
      s.visible = looked[at + 3] != 0f
      s.opacity = looked[at + 4]
      pressedNow[id.ordinal] = looked[at + 5] != 0f
      offNow[id.ordinal] = looked[at + 9] != 0f
      if (id.kind == ControlKind.STICK) {
        val i = stickIndex(id)
        stickPos[i][0] = looked[at + 6]
        stickPos[i][1] = looked[at + 7]
      }
      if (id.kind == ControlKind.DPAD) dpadBits = looked[at + 8].toInt()
    }
  }

  override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
    super.onSizeChanged(w, h, oldw, oldh)
    if (w == 0 || h == 0) return
    // Unsaved edits stay through a size change: everything scales with the view.
    NativePad.size(w.toFloat(), h.toFloat(), density, touchSlop)
    if (layout == null) {
      NativePad.mode(minimal, jewelHidden, editing)
      OverlayStore.read(context)?.let { NativePad.load(it) }
      layout = OverlayLayout(ControlId.entries.associateWithTo(LinkedHashMap()) { ControlSpec(it, 0f, 0f, 0f) })
    }
    sync()
  }

  private fun off(s: ControlSpec) = offNow[s.id.ordinal]

  // =========================================================== drawing

  override fun onDraw(canvas: Canvas) {
    super.onDraw(canvas)
    val l = layout ?: return
    if (editing) {
      drawEditBackdrop(canvas)
    }
    val cached = !editing && Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q && canvas.isHardwareAccelerated
    for (s in l.controls.values) {
      if (!editing && off(s)) {
        continue
      }
      // Each control at its own opacity; editing, a hidden one stays faint
      // where it is, so it can be selected and shown again.
      val opacity = if (s.visible) s.opacity else 0.25f
      if (cached) {
        drawCached(canvas, s, opacity)
        continue
      }
      val b = s.radius * ControlPainter.reach(s.id.kind) * 1.3f
      canvas.saveLayerAlpha(s.cx - b, s.cy - b, s.cx + b, s.cy + b, (opacity * 255).roundToInt())
      drawControl(canvas, s)
      canvas.restore()
    }
    if (editing) {
      val sel = selectedControl()
      if (sel != null) {
        drawSelection(canvas, l[sel])
      } else {
        editPaint.style = Paint.Style.FILL
        editPaint.textSize = 15f * density
        editPaint.textAlign = Paint.Align.CENTER
        editPaint.color = Color.argb(220, 255, 255, 255)
        editPaint.setShadowLayer(3f * density, 0f, 1f * density, Color.BLACK)
        canvas.drawText(hint, width / 2f, height * 0.42f, editPaint)
        editPaint.clearShadowLayer()
      }
    }
  }

  private val hint by lazy { context.getString(R.string.overlay_editor_hint) }

  /*
   * Playing: each control in its own display list and GPU layer, recorded
   * again only when it looks different (its state, its place), its opacity
   * applied as the layer is composited. Drawn whole at every touch event,
   * each through an offscreen layer with its gradients made anew, the
   * controls took the Galaxy Tab S9's render thread ~80% of a core while a
   * stick was held.
   */
  private data class Look(
    val cx: Float, val cy: Float, val r: Float,
    val pressed: Boolean, val kx: Float, val ky: Float, val dpad: Int,
  )

  private val nodes = HashMap<ControlId, RenderNode>()
  private val looks = HashMap<ControlId, Look>()

  private fun look(s: ControlSpec): Look = when (s.id.kind) {
    ControlKind.STICK -> {
      val i = stickIndex(s.id)
      Look(s.cx, s.cy, s.radius, pressedNow[s.id.ordinal], stickPos[i][0], stickPos[i][1], 0)
    }
    ControlKind.DPAD -> Look(s.cx, s.cy, s.radius, dpadBits != 0, 0f, 0f, dpadBits)
    else -> Look(s.cx, s.cy, s.radius, pressedNow[s.id.ordinal], 0f, 0f, 0)
  }

  @RequiresApi(Build.VERSION_CODES.Q)
  private fun drawCached(canvas: Canvas, s: ControlSpec, opacity: Float) {
    val node = nodes.getOrPut(s.id) { RenderNode(s.id.name).apply { setUseCompositingLayer(true, null) } }
    val look = look(s)
    if (looks[s.id] != look || !node.hasDisplayList()) {
      looks[s.id] = look
      val b = s.radius * ControlPainter.reach(s.id.kind) * 1.3f
      val left = floor(s.cx - b).toInt()
      val top = floor(s.cy - b).toInt()
      node.setPosition(left, top, ceil(s.cx + b).toInt(), ceil(s.cy + b).toInt())
      val c = node.beginRecording()
      c.translate(-left.toFloat(), -top.toFloat())
      drawControl(c, s)
      node.endRecording()
    }
    node.setAlpha(opacity)
    canvas.drawRenderNode(node)
  }

  private fun drawControl(canvas: Canvas, s: ControlSpec) {
    when (s.id.kind) {
      ControlKind.STICK -> {
        val i = stickIndex(s.id)
        painter.draw(canvas, s, pressedNow[s.id.ordinal], stickPos[i][0], stickPos[i][1])
      }
      ControlKind.DPAD -> painter.draw(canvas, s, dpadBits != 0, dpad = dpadBits)
      else -> painter.draw(canvas, s, pressedNow[s.id.ordinal])
    }
  }

  private fun drawEditBackdrop(canvas: Canvas) {
    canvas.drawColor(Color.argb(110, 0, 0, 0))
    editPaint.style = Paint.Style.STROKE
    editPaint.pathEffect = null
    editPaint.strokeWidth = 1f
    editPaint.color = Color.argb(30, 255, 255, 255)
    val step = height / 10f
    var x = width / 2f % step
    while (x < width) {
      canvas.drawLine(x, 0f, x, height.toFloat(), editPaint)
      x += step
    }
    var y = step
    while (y < height) {
      canvas.drawLine(0f, y, width.toFloat(), y, editPaint)
      y += step
    }
  }

  private fun drawSelection(canvas: Canvas, s: ControlSpec) {
    val b = s.radius * ControlPainter.reach(s.id.kind)
    box.set(s.cx - b, s.cy - b, s.cx + b, s.cy + b)
    editPaint.style = Paint.Style.STROKE
    editPaint.strokeWidth = 2f * density
    editPaint.pathEffect = dash
    editPaint.color = ACCENT
    canvas.drawRoundRect(box, 8f * density, 8f * density, editPaint)
    editPaint.pathEffect = null

    // The resize handle on the bottom-right corner, with a diagonal double arrow.
    val hr = handleRadius()
    editPaint.style = Paint.Style.FILL
    editPaint.color = ACCENT
    canvas.drawCircle(box.right, box.bottom, hr, editPaint)
    editPaint.style = Paint.Style.STROKE
    editPaint.strokeWidth = 2f * density
    editPaint.color = Color.WHITE
    canvas.drawCircle(box.right, box.bottom, hr, editPaint)
    val a = hr * 0.45f
    val hx = box.right
    val hy = box.bottom
    canvas.drawLine(hx - a, hy - a, hx + a, hy + a, editPaint)
    canvas.drawLine(hx + a, hy + a, hx + a * 0.1f, hy + a, editPaint)
    canvas.drawLine(hx + a, hy + a, hx + a, hy + a * 0.1f, editPaint)
    canvas.drawLine(hx - a, hy - a, hx - a * 0.1f, hy - a, editPaint)
    canvas.drawLine(hx - a, hy - a, hx - a, hy - a * 0.1f, editPaint)

    editPaint.style = Paint.Style.FILL
    editPaint.textSize = 14f * density
    editPaint.textAlign = Paint.Align.CENTER
    editPaint.color = Color.WHITE
    editPaint.setShadowLayer(3f * density, 0f, 1f * density, Color.BLACK)
    val title = if (s.visible) s.id.title else "${s.id.title} (hidden)"
    val ty = if (box.top - 8f * density > 20f * density) box.top - 8f * density else box.bottom + 22f * density
    canvas.drawText(title, s.cx, ty, editPaint)
    editPaint.clearShadowLayer()
  }

  private fun handleRadius() = max(14f * density, height * 0.03f) // tp_handle_radius

  // =========================================================== touches

  override fun onTouchEvent(event: MotionEvent): Boolean {
    if (layout == null) return false
    val index = event.actionIndex
    val pointer = event.getPointerId(index)
    var did = 0
    when (event.actionMasked) {
      MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN ->
        did = NativePad.down(pointer, event.getX(index), event.getY(index))
      MotionEvent.ACTION_MOVE -> for (i in 0 until event.pointerCount) {
        did = did or NativePad.move(event.getPointerId(i), event.getX(i), event.getY(i))
      }
      MotionEvent.ACTION_POINTER_UP -> did = NativePad.up(pointer)
      MotionEvent.ACTION_UP -> {
        did = NativePad.up(pointer)
        NativePad.release() // the last finger: nothing can still be held
      }
      MotionEvent.ACTION_CANCEL -> {
        NativePad.release()
        did = NativePad.REDRAW
      }
    }
    if (did != 0) sync()
    if (did and NativePad.EDITED != 0) {
      onSelectionChanged?.invoke(selectedControl())
      onLayoutChanged?.invoke()
    }
    if (did and NativePad.OPEN_MENU != 0) onMenuButtonTapped?.invoke()
    if (editing) {
      invalidate()
    } else if (did and NativePad.REDRAW != 0) {
      redrawWanted()
    }
    return true
  }

  /* Playing: a look changed, drawn once the gate lets it (drawGate), tried
   * again each display frame till then. */
  private var wantedSince = 0L

  private fun redrawWanted() {
    if (wantedSince == 0L) {
      wantedSince = SystemClock.uptimeMillis()
    }
    tryRedraw()
  }

  private val retryRedraw = Runnable { tryRedraw() }

  private fun tryRedraw() {
    if (wantedSince == 0L) {
      return
    }
    removeCallbacks(retryRedraw)
    if (drawGate?.invoke(wantedSince) == false) {
      postOnAnimation(retryRedraw)
      return
    }
    wantedSince = 0L
    invalidate()
  }

  fun resetAllInputs() {
    NativePad.release()
    sync()
    invalidate()
  }

  override fun onDetachedFromWindow() {
    removeCallbacks(retryRedraw)
    wantedSince = 0L
    resetAllInputs()
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
      nodes.values.forEach { it.discardDisplayList() }
    }
    nodes.clear()
    looks.clear()
    super.onDetachedFromWindow()
  }

  override fun onVisibilityChanged(changedView: View, visibility: Int) {
    super.onVisibilityChanged(changedView, visibility)
    if (changedView === this && visibility != VISIBLE) {
      resetAllInputs()
    }
  }

  private fun stickIndex(id: ControlId) = if (id == ControlId.LEFT_STICK) 0 else 1

  // ---------------------------------------------------------------- editing

  /** The control being edited, or null. */
  fun selectedControl(): ControlId? = ControlId.entries.getOrNull(NativePad.selected())

  /**
   * The selected control's size against its default, in percent; none
   * selected, every control's if they share one, else null (they differ).
   */
  fun scalePercent(): Int? = NativePad.scalePercent().takeIf { it >= 0 }

  fun isSelectedVisible(): Boolean = selectedControl()?.let { layout?.get(it)?.visible } ?: true

  /** Grows or shrinks the selected control (none selected: every control, each in place). */
  fun resize(factor: Float) = edited { NativePad.resize(factor) }

  /** Hides the selected control, or shows it again (the jewel always stays: it opens the menu). */
  fun toggleSelectedVisible() = edited { NativePad.toggleVisible() }

  /**
   * The selected control's opacity in percent; none selected, every
   * control's if they share one, else null (they differ).
   */
  fun opacityPercent(): Int? = NativePad.opacityPercent().takeIf { it >= 0 }

  /** Makes the selected control (none selected: every control) more or less see-through. */
  fun changeOpacity(delta: Float) = edited { NativePad.changeOpacity(delta) }

  /** Keeps the layout for the next game and the next edit. */
  fun saveLayout() {
    if (layout == null) return
    NativePad.save()?.let { OverlayStore.write(context, it) }
  }

  /** The default layout (kept once saved). */
  fun resetLayout() = edited {
    NativePad.reset()
    onSelectionChanged?.invoke(null)
  }

  /** Drops unsaved edits. */
  fun reloadLayout() = edited {
    NativePad.reset()
    OverlayStore.read(context)?.let { NativePad.load(it) }
    onSelectionChanged?.invoke(null)
  }

  private fun edited(change: () -> Unit) {
    if (layout == null) return
    change()
    sync()
    onLayoutChanged?.invoke()
    invalidate()
  }

  private companion object {
    val ACCENT = 0xFF8BC34A.toInt()
  }
}
