/*
 * samd21usbDevice.h
 *
 * Created: 13/08/2024 18:02:49
 *  Author: Tim
 */

#define SAMUSBV71_MAX_EPS 10

#ifndef SAMV71USBDEVICE_H_
#define SAMV71USBDEVICE_H_
#include <stdalign.h>
#include <sam.h>
#include "../../core/usbDev.h"
#include "../../core/usbEndpoint.h"

extern "C" void USB_Handler();

class samV71usbEndpoint : public usbHardwareEndpoint
{
  public:
    samV71usbEndpoint(usbEndpoint *parent, uint8_t epIdx);
    uint8_t sizeCode(usbEndpoint::endpointSize sz);
    uint8_t typeCode(usbEndpoint::endpointType type);
    void configure();

    void read(uint16_t msgSize);
    uint16_t write(uint8_t *data, uint16_t nBytes);
    void writeZLP();
    void writeStall();
        
    void readComplete();
    
    private:
      uint8_t m_epIdx;
      uint8_t *dataBuffer;
};


class samV71usbDevice : public usbDev
{
  friend void USBHS_Handler();

  public:
    enum class clockSource : uint8_t { xtal12MHz=0, xtal16MHz };
    samV71usbDevice(samV71usbDevice::clockSource clkSrc=samV71usbDevice::clockSource::xtal12MHz);

    void attach();

  protected:
    void initialiseHardware();
    void hardwareExec(uint64_t millis);
    void setAddress(uint8_t addr);
    void setMode(usbModeTypes mode);

    // Endpoint buffers
    bool allocateEndpointBuffer(uint8_t **buffer, uint16_t bufferSize);
    
  private:
    void configureClock();
    void configurePins();
    bool addEndpointToHardware(uint8_t idx, usbEndpoint *ep);
    void readComplete(uint8_t dEp, uint8_t bnk);

    void interruptHandler();
    void configureEndpoint(uint8_t idx);

    samV71usbEndpoint *epMgt[SAMUSBV71_MAX_EPS]; // Pointers to hardware endpoints to simplify configuration after USB Reset.
    
    samV71usbDevice::clockSource m_clkSrc;
};


typedef union {
  struct {
    uint8_t  res4:   1;
    uint8_t  alloc:  1;
    uint8_t  epbk:   2;
    uint8_t  epsize: 3;
    uint8_t  res3:   1;
    uint8_t  epdir:  1;
    uint8_t  autosw: 1;
    uint8_t  res2:   1;
    uint8_t  eptype: 2;
    uint8_t  nbtrans:2;
    uint8_t  res1:   1;
    uint16_t res0;
  };
  uint32_t reg;    
} USBHS_DEVEPTCFG_t;


typedef union {
  struct {
    uint8_t  txIn:         1;    
    uint8_t  rxOut:        1;    
    uint8_t  rxSetup:      1;    
    uint8_t  nakOut:       1;    
    uint8_t  nakIn:        1;    
    uint8_t  overflow:     1;    
    uint8_t  stalled:      1;    
    uint8_t  shortPackets: 1;    
    uint8_t  res0:         4;   
    uint8_t  nbusybks:     1;
    uint8_t  killInBank:   1;
    uint8_t  FiFoControl:  1;
    uint8_t  res1:         1;
    uint8_t  epIntDisable: 1;
    uint8_t  nyetDisable:  1;
    uint8_t  resetDataToggle: 1;
    uint8_t  stallRequest: 1;
    uint8_t res2:4;
    uint8_t res3;
  };
  uint32_t reg;
} USBHS_DEVEPTIER_t;

typedef union {
  struct {
    uint8_t suspend:           1;    
    uint8_t microStartOfFrame: 1;    
    uint8_t startOfFrame:      1;
    uint8_t endOfReset:        1;
    uint8_t wakeup:            1;    
    uint8_t endOfResume:       1;   
    uint8_t upstreamResume:    1;    
    uint8_t res1:5;
    uint8_t pep0:1;
    uint8_t pep1:1;
    uint8_t pep2:1;
    uint8_t pep3:1;
    uint8_t pep4:1;
    uint8_t pep5:1;
    uint8_t pep6:1;
    uint8_t pep7:1;
    uint8_t pep8:1;
    uint8_t pep9:1;
    uint8_t res0:3;
    uint8_t dma0:1;
    uint8_t dma1:1;
    uint8_t dma2:1;
    uint8_t dma3:1;
    uint8_t dma4:1;
    uint8_t dma5:1;
    uint8_t dma6:1;
  };
  uint32_t reg;
}USBHS_DEVISR_t;

typedef union {
  struct{
    uint8_t  txIn:        1;    
    uint8_t  rxOut:       1;    
    uint8_t  rxSetup:     1;    
    uint8_t  nakOut:      1;
    uint8_t  nakIn:       1;    
    uint8_t  overflow:    1;    
    uint8_t  stalled:     1;    
    uint8_t  shortPacket: 1;    
    uint8_t  dtSeq:       2;    
    uint8_t  res2:        2;    
    uint8_t  nBusyBanks:  2;    
    uint8_t  currentBank: 2;    
    uint8_t  rwAllowed:   1;    
    uint8_t  ctrlDir:     1;        
    uint8_t  cfgOK:       1;        
    uint8_t  res1:        1;
    uint16_t byteCount:  11;
    uint8_t  res0:        1;
  };
  uint32_t reg;
}USBHS_DEVEPTISR_t;

#endif /* SAMV71USBDEVICE_H_ */
