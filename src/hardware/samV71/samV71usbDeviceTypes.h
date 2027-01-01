#ifndef SAMV71USBDEVICETYPES_H_
#define SAMV71USBDEVICETYPES_H_
#include <stdalign.h>
#include <stdint.h>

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

#endif
