package dev.halim.knobdroid

import dev.halim.knobdroid.usb.UsbHelper
import org.junit.Assert.assertEquals
import org.junit.Test

class UsbHelperTest {
  @Test
  fun calculateVolumeHex_mapsEndpoints() {
    assertEquals(0x7FFF, UsbHelper.calculateVolumeHex(100))
    assertEquals(0, UsbHelper.calculateVolumeHex(0))
  }
}
