// DasSim: M5GFX's Panel_AMOLED (and the Bus_SPI that feeds it) for the SDL
// window. On the watch these drive the CO5300 AMOLED over quad SPI; here the
// panel *is* the SDL panel, so firmware that builds its own M5GFX device with
// a custom Panel_AMOLED subclass (like M5Stack's factory firmware) draws into
// DasSim's window unchanged. Panel commands (init lists, brightness) are
// accepted and ignored.
#pragma once
#include <SDL.h>
#include <lgfx/v1/platforms/sdl/Panel_sdl.hpp>

#ifndef SPI2_HOST
#define SPI1_HOST 0
#define SPI2_HOST 1
#define SPI3_HOST 2
#endif
#ifndef SPI_DMA_CH_AUTO
#define SPI_DMA_DISABLED 0
#define SPI_DMA_CH_AUTO 3
#endif

extern "C" void dassim_configure_amoled(void* panel, int* w, int* h);

namespace lgfx
{
 inline namespace v1
 {
  // Bus_SPI's settings, kept so firmware can fill them in; nothing is sent.
  struct Bus_SPI : public Bus_NULL
  {
    struct config_t
    {
      uint32_t freq_write = 16000000;
      uint32_t freq_read = 8000000;
      int16_t pin_sclk = -1, pin_miso = -1, pin_mosi = -1, pin_dc = -1;
      int16_t pin_io0 = -1, pin_io1 = -1, pin_io2 = -1, pin_io3 = -1;
      uint8_t spi_mode = 0;
      bool spi_3wire = true;
      bool use_lock = true;
      int dma_channel = 0;
      int spi_host = 0;
    };
    const config_t& config(void) const { return _cfg; }
    void config(const config_t& cfg) { _cfg = cfg; }
    bus_type_t busType(void) const override { return bus_type_t::bus_spi; }
   private:
    config_t _cfg;
  };

  struct Panel_AMOLED : public Panel_sdl
  {
    Panel_AMOLED(void) {}

    bool init(bool use_reset) override
    {
      // Show the panel's memory area. DasSim draws the StopWatch frame around it.
      int w = _cfg.panel_width, h = _cfg.panel_height;
      dassim_configure_amoled(this, &w, &h);
      _cfg.memory_width = _cfg.panel_width = w;
      _cfg.memory_height = _cfg.panel_height = h;
      _cfg.offset_x = _cfg.offset_y = 0;
      return Panel_sdl::init(use_reset);
    }

    void command_list(const uint8_t*) {}
    void setBrightness(uint8_t brightness) override { _brightness = brightness; }
    uint8_t getBrightness(void) const { return _brightness; }

    // The real panel can draw through a PSRAM frame buffer; the SDL panel
    // already is one, so it stands in for itself.
    bool initPanelFb(void) { return true; }
    Panel_AMOLED* getPanelFb(void) { return this; }
    void deinitPanelFb(void) {}

   protected:
    uint8_t _brightness = 128;
  };
 }
}
