#include "samv71usbDevice.h"
#include "sam.h"
#include <string.h>

#include <stdio.h>

#define USBHS_FIFO_ADDR(ep) ((volatile uint32_t *)(0xA0100000UL + (0x10000UL * (ep))))

#define Clr_bits(lvalue, mask)  ((lvalue) &= ~(mask))
#define Set_bits(lvalue, mask)  ((lvalue) |=  (mask))
#define Tgl_bits(lvalue, mask)  ((lvalue) ^=  (mask))
#define Tst_bits( value, mask)  (Rd_bits(value, mask) != 0)

//! @name USBHS device attach control
//! These macros manage the USBHS Device attach.
//! @{
//! Detaches from USB bus
#define udd_detach_device()               (Set_bits(USBHS->USBHS_DEVCTRL, USBHS_DEVCTRL_DETACH))
//! Attaches to USB bus
#define udd_attach_device()               (Clr_bits(USBHS->USBHS_DEVCTRL, USBHS_DEVCTRL_DETACH))
//! Test if the device is detached
#define Is_udd_detached()                 (Tst_bits(USBHS->USBHS_DEVCTRL, USBHS_DEVCTRL_DETACH))
//! @}

static samV71usbDevice *_samv71usb_usbHw;

extern "C" {
  void USBHS_Handler(){
    _samv71usb_usbHw->interruptHandler();
  }
};

void samV71usbDevice::interruptHandler(){
  // USB Interrupt handler
  uint8_t i;
  USBHS_DEVISR_t sysIntStatus;
  USBHS_DEVEPTISR_t epIntStatus;
  
  sysIntStatus.reg=USBHS->USBHS_DEVISR;
  USBHS->USBHS_DEVICR=0x7F; // Clear global USB interrupts
  
  if (sysIntStatus.suspend==1){
    Set_bits(USBHS->USBHS_CTRL, 1<<14);
  }      
    
  if (sysIntStatus.wakeup==1){
    Clr_bits(USBHS->USBHS_CTRL, 1<<14);
  } 
    
  if (sysIntStatus.endOfReset==1){
    // End of reset
    for (i=0;i<maxHardwareEndpoints;i++){
      if (epMgt[i]!=nullptr) epMgt[i]->configure();
    }
  }

  for (i=0;i<maxHardwareEndpoints;i++){
    epIntStatus.reg=USBHS->USBHS_DEVEPTISR[i];

    if (epMgt[i]==nullptr){
      USBHS->USBHS_DEVEPTICR[i]=0xFF;
      continue;
    }      

    if (epIntStatus.rxSetup==1){
      epMgt[i]->interrupt(usbHardwareEndpoint::interruptType::dataRx, epIntStatus.byteCount); // OUT (from host) transaction
      USBHS->USBHS_DEVEPTICR[i] = 1 << 2; // Clear RxSetup
    }
    if (epIntStatus.rxOut==1){
      epMgt[i]->interrupt(usbHardwareEndpoint::interruptType::dataRx, epIntStatus.byteCount); // OUT (from host) transaction
      USBHS->USBHS_DEVEPTICR[i] = 1 << 1; // Clear Rx Interrupt
    }
    if (epIntStatus.txIn==1){
      epMgt[i]->isWriting=false;
      epMgt[i]->interrupt(usbHardwareEndpoint::interruptType::dataTx, 0); // IN (to host) transaction
      USBHS->USBHS_DEVEPTICR[i] = 1 << 0; // Clear Tx Interrupt
    }
    USBHS->USBHS_DEVEPTICR[i]=0xFF;
  }

}

samV71usbDevice::samV71usbDevice(samV71usbDevice::clockSource clkSrc) : usbDev() {
  uint8_t i;
  maxHardwareEndpoints=SAMUSBV71_MAX_EPS;  // Maximum number of endpoints supported by this hardware - used in usbDev.
  _samv71usb_usbHw=this;
  m_clkSrc=clkSrc;
  for (i=0;i<maxHardwareEndpoints;i++) epMgt[i]=nullptr;
}

bool samV71usbDevice::addEndpointToHardware(uint8_t idx, usbEndpoint *ep){
  uint8_t i;
  printf("Add endpoint to hardware\r\n");
  
  for (i=0;i<maxHardwareEndpoints;i++){
    if (epMgt[i]==nullptr){
      printf("Endpoint %i is free.\r\n");
      epMgt[i]=new samV71usbEndpoint(ep, i);
      epMgt[i]->configure();
      ep->setHardwareEndpoint(i, epMgt[i]);
      return true; 
    }
  }

  return false;
}

void samV71usbDevice::initialiseHardware(){
  printf("Configuring pins\r\n");
  configurePins();
  UTMI->UTMI_OHCIICR=0;
  
  printf("Configuring clock\r\n");
  configureClock();
  
  printf("Configuring USB subsystem\r\n");
//  NVIC_SetPriority((IRQn_Type) ID_USBHS, UDD_USB_INT_LEVEL);
//  NVIC_EnableIRQ((IRQn_Type) ID_USBHS);
  
  PMC->PMC_FSMR |= PMC_FSMR_USBAL;
   
  USBHS->USBHS_CTRL = USBHS_CTRL_UIMOD_DEVICE;
  
  USBHS->USBHS_CTRL = USBHS_CTRL_UIMOD_DEVICE | USBHS_CTRL_USBE | USBHS_CTRL_VBUSHWC;

//  Set_bits(USBHS->USBHS_DEVIER, 1);
//  Set_bits(USBHS->USBHS_DEVIER, 1 << 3);
//  Set_bits(USBHS->USBHS_DEVIER, 1 << 4);
  
//  NVIC_SetPriority((IRQn_Type) ID_USBHS, UDD_USB_INT_LEVEL);
//  NVIC_EnableIRQ((IRQn_Type) ID_USBHS);
}

/*!
 * This function configures the clocks required for USB. It expects a 12MHz main crystal.
 */
void samV71usbDevice::configureClock(){
  uint32_t pcr;
  
  PMC->PMC_WPMR  = 0x504D4300; // Unlock PMC registers - page 298

  printf("Start USB Peripheral clock\r\n");
  PMC->PMC_PCER1 = 1 << 2; // Enable PID34

  printf("Start UTMI PLL\r\n");
  if (m_clkSrc==samV71usbDevice::clockSource::xtal12MHz) UTMI->UTMI_CKTRIM = 0; // 12MHz Base frequency
  if (m_clkSrc==samV71usbDevice::clockSource::xtal16MHz) UTMI->UTMI_CKTRIM = 1; // 16MHz Base frequency
  
  PMC->CKGR_UCKR = CKGR_UCKR_UPLLCOUNT(3) | CKGR_UCKR_UPLLEN; // Enable 
  /* Wait UTMI PLL Lock Status */
//  while (!(PMC->PMC_SR & PMC_SR_LOCKU));
  printf("PMC_SR 0 = 0x%04x\r\n", PMC->PMC_SR);
  while ((PMC->PMC_SR & PMC_SR_LOCKU)==0);
  {
    printf("PMC_SR 1 = 0x%04x\r\n", PMC->PMC_SR);
  }

  printf("PMC_SR 2 = 0x%04x\r\n", PMC->PMC_SR);

//  PMC->PMC_PCR = 34 & 0x7F;
//  pcr = PMC->PMC_PCR | PMC_PCR_EN | PMC_PCR_CMD;
//  PMC->PMC_PCR = pcr;

  printf("Enabling USB Clock\r\n");
  PMC->PMC_USB = PMC_USB_USBS | PMC_USB_USBDIV(0);
  PMC->PMC_SCER = PMC_SCER_USBCLK;
/*  
  UTMI->UTMI_CKTRIM=0; // 12MHz reference clock
  PMC->CKGR_UCKR=(32 << 20) | (1<<16);
  // Wait for clock to be ready
  while (PMC->PMC_SR & PMC_SR_LOCKU_Msk);

  PMC->PMC_USB=1;                     // USB Clock source from UPLL
  PMC->PMC_SCER=PMC_SCER_USBCLK_Msk;  // Enable USB Clock
  
  PMC->PMC_WPMR  = 0x504D4301; // Lock PMC registers - page 298
  */
}

void samV71usbDevice::configurePins(){
}

void samV71usbDevice::attach(){
//  uint32_t flags;
//  flags = cpu_irq_save();
  udd_attach_device();
  
//  USBHS->USBHS_DEVCTRL.bit.DETACH=0; //, USBHS_DEVCTRL_DETACH)
  
/*
  // At startup the USB bus state is unknown,
  // therefore the state is considered IDLE to not miss any USB event
  udd_sleep_mode(true);
  otg_unfreeze_clock();

  // This section of clock check can be improved with a check of
  // USB clock source via sysclk()
  // Check USB clock because the source can be a PLL
  while (!Is_otg_clock_usable());

  // Authorize attach if Vbus is present
  udd_attach_device();
  // Enable USB line events
  udd_enable_reset_interrupt();
  udd_enable_suspend_interrupt();
  udd_enable_wake_up_interrupt();
  udd_enable_sof_interrupt();
  // Reset following interupts flag
  udd_ack_reset();
  udd_ack_sof();
  udd_ack_msof();
  // The first suspend interrupt must be forced
  // The first suspend interrupt is not detected else raise it
  udd_raise_suspend();

  udd_ack_wake_up();
  otg_freeze_clock();
  cpu_irq_restore(flags);
*/
}

void samV71usbDevice::hardwareExec(uint64_t millis){
//  if (USB->DEVICE.CTRLB.bit.DETACH==1) USB->DEVICE.CTRLB.bit.DETACH=0; // Attach to USB BUS
//  interruptHandler();
}

// Set device address on bus.
void samV71usbDevice::setAddress(uint8_t addr){
//  USB->DEVICE.DADD.bit.ADDEN = 0x00;
//  USB->DEVICE.DADD.bit.DADD  = addr & 0x7F;
//  USB->DEVICE.DADD.bit.ADDEN = 1;
  
//  USB->DEVICE.DADD.reg = USB_DEVICE_DADD_ADDEN | USB_DEVICE_DADD_DADD(addr);
}

void samV71usbDevice::setMode(usbModeTypes mode){
  /*
  switch(mode){
    case usbModeTypes::None:
      break;
    case usbModeTypes::LowSpeed:
      USB->DEVICE.CTRLB.bit.SPDCONF=0x01;
      break;
    case usbModeTypes::HighSpeed:
      USB->DEVICE.CTRLB.bit.SPDCONF=0x02;
      break;
    case usbModeTypes::FullSpeed:
      USB->DEVICE.CTRLB.bit.SPDCONF=0x00;
      break;
    case usbModeTypes::TestModeHighSpeed:
      USB->DEVICE.CTRLB.bit.OPMODE2=1;
      USB->DEVICE.CTRLB.bit.SPDCONF=0x03;
      break;
    case usbModeTypes::TestModeNAK:
      USB->DEVICE.CTRLB.bit.OPMODE2=1;
      USB->DEVICE.CTRLB.bit.GNAK=1;
      break;
    case usbModeTypes::TestModeJ:
      USB->DEVICE.CTRLB.bit.OPMODE2=1;
      USB->DEVICE.CTRLB.bit.TSTJ=1;
      break;
    case usbModeTypes::TestModeK:
      USB->DEVICE.CTRLB.bit.OPMODE2=1;
      USB->DEVICE.CTRLB.bit.TSTK=1;
      break;
    case usbModeTypes::TestModePacket:
      USB->DEVICE.CTRLB.bit.OPMODE2=1;
      USB->DEVICE.CTRLB.bit.TSTPCKT=1;
      break;

    case usbModeTypes::Host:
    case usbModeTypes::Device:
      // Ignored so the compiler doesn't produce warning (these modes are not relevant here)
      break;
  }
  */
}

bool samV71usbDevice::allocateEndpointBuffer(uint8_t **buffer, uint16_t bufferSize){
    *buffer = new uint8_t[bufferSize];
    memset(*buffer, 0, bufferSize);
    return true;
}




samV71usbEndpoint::samV71usbEndpoint(usbEndpoint *parent, uint8_t epIdx) : usbHardwareEndpoint(parent)
{
  m_epIdx=epIdx;
  
  /*
  ep  = &USB->DEVICE.DeviceEndpoint[epIdx];
  in  = &hwEp[epIdx].in;
  out = &hwEp[epIdx].out;
  */
}

uint8_t samV71usbEndpoint::sizeCode(usbEndpoint::endpointSize sz){
  switch(sz){
    case usbEndpoint::endpointSize::b8:    return 0x00;
    case usbEndpoint::endpointSize::b16:   return 0x01;
    case usbEndpoint::endpointSize::b32:   return 0x02;
    case usbEndpoint::endpointSize::b64:   return 0x03;
    case usbEndpoint::endpointSize::b128:  return 0x04;
    case usbEndpoint::endpointSize::b256:  return 0x05;
    case usbEndpoint::endpointSize::b512:  return 0x06;
    case usbEndpoint::endpointSize::b1023: return 0x07;
  };
  return 0x00;
}

uint8_t samV71usbEndpoint::typeCode(usbEndpoint::endpointType type){
  switch(type){
    case usbEndpoint::endpointType::control:    return 0x00;
    case usbEndpoint::endpointType::isochronos: return 0x01;
    case usbEndpoint::endpointType::bulk:       return 0x02;
    case usbEndpoint::endpointType::interrupt:  return 0x03;
  }
  return 0x00;
}

void samV71usbEndpoint::configure(){
  USBHS_DEVEPTCFG_t epCfg; epCfg.reg=0;
  USBHS_DEVEPTIER_t epIer; epIer.reg=0;
  
  epCfg.alloc  = 1; // Auto allocate memory
  epCfg.epsize = sizeCode(m_parent->size); // Endpoint size
  if (m_parent->dir==usbEndpoint::endpointDirection::in)  epCfg.epdir=1;
  if (m_parent->type==usbEndpoint::endpointType::control) epCfg.epdir=0;
  epCfg.nbtrans = 1; //One transaction per microframe (default)
  
  epCfg.eptype = typeCode(m_parent->type);

// Configure interrupts
  epIer.rxSetup = 1;
  epIer.rxOut   = 1;
  epIer.txIn    = 1;
  
  USBHS->USBHS_DEVEPT |= 1<<m_epIdx; // Enable endpoint
  Set_bits(USBHS->USBHS_DEVIER, 1 << (12+m_epIdx));
  
  USBHS->USBHS_DEVEPTCFG[m_epIdx]=epCfg.reg;
  USBHS->USBHS_DEVEPTIER[m_epIdx]=epIer.reg;
    
  isWriting=false;
}

void samV71usbEndpoint::read(uint16_t msgSize){
  uint16_t i;
  
  // Read from hardware into endpoint buffer.
  volatile uint32_t *fifo=USBHS_FIFO_ADDR(m_epIdx);
  for (i=0;i<msgSize;i++) m_parent->outBuffer[i]=fifo[i];
}  

void samV71usbEndpoint::readComplete(){
  /*
  out->PCKSIZE.bit.BYTE_COUNT=0;
  out->PCKSIZE.bit.MULTI_PACKET_SIZE=0;
  ep->EPSTATUSCLR.bit.BK0RDY=1;
  ep->EPINTFLAG.bit.TRCPT0=1;

  ep->EPINTFLAG.bit.RXSTP=1;
  */
}

uint16_t samV71usbEndpoint::write(uint8_t *data, uint16_t nBytes){
  /*
  isWriting=true;
  if (data!=nullptr && nBytes>0) memcpy(m_parent->inBuffer, data, nBytes);
   
  in->PCKSIZE.bit.BYTE_COUNT=nBytes;
  in->PCKSIZE.bit.MULTI_PACKET_SIZE=0;
  in->PCKSIZE.bit.AUTO_ZLP=1;
  
  ep->EPINTFLAG.bit.TRCPT1=1;  // Clear Transfer complete flag
  ep->EPINTFLAG.bit.TRFAIL1=1;  // Clear Transfer failure flag
  ep->EPSTATUSCLR.bit.STALLRQ1=1;
  ep->EPSTATUSSET.bit.BK1RDY=1;
*/
  /* Wait for transfer to complete */
/*  if (m_parent->async){
    while (ep->EPINTFLAG.bit.TRCPT1==0 && ep->EPINTFLAG.bit.TRFAIL1==0){ }
    isWriting=false;
    if (ep->EPINTFLAG.bit.TRCPT1==1)  return nBytes;
  }
  */
  return 0;
}

void samV71usbEndpoint::writeZLP(){
  uint8_t data=0;
  write(&data, 0);
}

void samV71usbEndpoint::writeStall(){
//  ep->EPSTATUSSET.bit.STALLRQ1=1;
}
