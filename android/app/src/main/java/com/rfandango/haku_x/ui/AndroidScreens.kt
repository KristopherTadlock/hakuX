package com.rfandango.haku_x.ui

import android.content.Context
import androidx.compose.runtime.Composable
import com.rfandango.haku_x.GpuDriverHelper
import com.rfandango.haku_x.R
import com.rfandango.haku_x.ui.controls.ControlsEditorScreen
import com.rfandango.haku_x.ui.driver.GpuDriverScreen

/** The screens only Android has, and the GPU driver in use as the shared ones tell of it. */
class AndroidScreens(private val context: Context) : HostScreens {
  @Composable
  override fun ControlsEditor(onClose: () -> Unit) = ControlsEditorScreen(onClose)

  @Composable
  override fun GpuDriver(onBack: () -> Unit) = GpuDriverScreen(onBack)

  // other drivers load on Adreno (Turnip, say) and Mali; the item still names the driver in use elsewhere
  override val customDrivers by lazy { GpuDriverHelper.supportsCustomDriverLoading() }

  override fun driverLabel(): String {
    GpuDriverHelper.init(context)
    if (!GpuDriverHelper.supportsCustomDriverLoading()) {
      return context.getString(R.string.settings_gpu_driver_not_supported)
    }
    val d = GpuDriverHelper.getActiveDriver() ?: return context.getString(R.string.settings_gpu_driver_system)
    val name = d.name ?: context.getString(R.string.settings_gpu_driver_custom)
    return d.driverVersion?.let { context.getString(R.string.settings_gpu_driver_active_version, name, it) } ?: name
  }

  override fun driverName(): String? {
    GpuDriverHelper.init(context)
    return GpuDriverHelper.getInstalledDriverName()
  }

  override fun turnipRecommended() = GpuDriverHelper.turnipRecommended(context)
}
