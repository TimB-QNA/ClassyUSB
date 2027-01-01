#include "samV71usbDevice.h"
#include <sam.h>
#include <string.h>
#include <stdio.h>


#define USBHS_FIFO_ADDR(ep) ((volatile uint32_t *)(0xA0100000UL + (0x10000UL * (ep))))

#define USBHS_RAM_ADDR 0xA0100000u

/*! Endpoint status flags the interrupt handler acknowledges directly:
 *  SHORTPACKET, STALLEDI, OVERFI, NAKINI and NAKOUTI.
 *
 *  TXINI, RXSTPI and RXOUTI are deliberately absent. Clearing TXINI on a
 *  control endpoint transmits the bank (38.5.2.11) and clearing either receive
 *  flag frees the bank (38.6), so those three belong to sendIN() and
 *  readComplete(), which clear them alongside the data they relate to.
 */
#define SAMV71USB_EPT_ACK_MASK 0xF8u

//! Iterations to spin waiting for an IN bank to become free before giving up.
#define SAMV71USB_IN_TIMEOUT 0x00100000u

//! Set to 1 to trace IN transfers. The per-byte printf runs between the
//! packets of a single transfer, inside the ISR, and is slow enough to change
//! the timing of a control transfer - leave it off unless you need it.
#define SAMV71USB_DEBUG_IN 1

//! Get 64-, 32-, 16- or 8-bit access to FIFO data register of selected endpoint.
//! @param ep Endpoint of which to access FIFO data register
//! @param scale Data scale in bits: 64, 32, 16 or 8
//! @return Volatile 64-, 32-, 16- or 8-bit data pointer to FIFO data register
//! @warning It is up to the user of this macro to make sure that all accesses
//! are aligned with their natural boundaries except 64-bit accesses which
//! require only 32-bit alignment.
//! @warning It is up to the user of this macro to make sure that used HSB
//! addresses are identical to the DPRAM internal pointer modulo 32 bits.
#define TPASTE3( a, b, c)                         a##b##c
#define endpoint_fifo_access(ep, scale) (((volatile TPASTE3(uint, scale, _t) (*)[0x8000 / ((scale) / 8)])USBHS_RAM_ADDR)[(ep)])

#define Clr_bits(lvalue, mask)  ((lvalue) &= ~(mask))
#define Set_bits(lvalue, mask)  ((lvalue) |=  (mask))
#define Tgl_bits(lvalue, mask)  ((lvalue) ^=  (mask))
#define Tst_bits( value, mask)  (Rd_bits(value, mask) != 0)

static samV71usbDevice *_samv71usb_usbHw;

extern "C" {
  void USBHS_Handler(){
    _samv71usb_usbHw->interruptHandler();
    USBHS->USBHS_DEVICR=0x7F;
  }
};

void samV71usbDevice::interruptHandler(){
  // USB Interrupt handler
  uint8_t i;
  USBHS_DEVISR_t sysIntStatus;
  USBHS_DEVEPTISR_t epIntStatus;
 
  sysIntStatus.reg=USBHS->USBHS_DEVISR;
  
//  printf("ISR = 0x%08lx\r\n", sysIntStatus.reg);
  
  if (sysIntStatus.suspend==1){
//    printf("Suspend\r\n");
//    USBHS->USBHS_DEVICR=1;
  }      
    
//   if (sysIntStatus.wakeup==1){
//    printf("Wake\r\n");
//    Clr_bits(USBHS->USBHS_CTRL, 1<<14);  
//    m_suspended=false;
//  } 

/*
  if (sysIntStatus.suspend==1)      USBHS->USBHS_DEVICR=1;
  if (sysIntStatus.startOfFrame==1) USBHS->USBHS_DEVICR=1<<2;
  if (sysIntStatus.wakeup==1)       USBHS->USBHS_DEVICR=1<<4;
*/    
  if (sysIntStatus.endOfReset==1){
    // End of reset
//    USBHS->USBHS_DEVICR=1<<3;
//    USBHS->USBHS_DEVEPT=1;
    for (i=0;i<maxHardwareEndpoints;i++) if (epMgt[i]!=nullptr) epMgt[i]->enable();
  }

  if ((sysIntStatus.reg & 0x3FF000)>0){
    // Handle endpoint interrupts
    for (i=0;i<maxHardwareEndpoints;i++){
      if (epMgt[i]==nullptr) continue; // Endpoint not in use - nothing to dispatch to.
      epIntStatus.reg=USBHS->USBHS_DEVEPTISR[i];
//      if (epMgt[i]!=nullptr) printf("EP %u - Sts 0x%08lx\r\n", i, epIntStatus.reg);
    
      if (epIntStatus.rxSetup==1){
//        printf("Setup\r\n");
        epMgt[i]->interrupt(usbHardwareEndpoint::interruptType::dataRx, epIntStatus.byteCount); // OUT (from host) transaction
      }
      if (epIntStatus.rxOut==1){
        epMgt[i]->interrupt(usbHardwareEndpoint::interruptType::dataRx, epIntStatus.byteCount); // OUT (from host) transaction
        Set_bits(USBHS->USBHS_DEVEPTICR[i], 1 << 1 ); // Clear Rx
      }
      // Continue a multi-packet transfer. Endpoints that complete synchronously
      // inside write() are skipped: epIntStatus was sampled before the SETUP was
      // handled, so txIn is typically set for them too and acting on it here
      // would report a spurious transmitComplete().
      if (epIntStatus.txIn==1 && epMgt[i]->interruptDriven()){
        // TXINI is deliberately not cleared here - on a control endpoint that
        // transmits the bank (38.5.2.11), and for any endpoint the clear belongs
        // in sendIN() next to the data. Mask the interrupt off when the transfer
        // is over so it stops re-firing; driveIN() re-enables it for the next one.
        if (epMgt[i]->sendIN()!=samV71usbEndpoint::inResult::morePending){
          epMgt[i]->isWriting=false;
          USBHS->USBHS_DEVEPTIDR[i] = USBHS_DEVEPTIDR_TXINEC; // stop the interrupt re-firing
          epMgt[i]->interrupt(usbHardwareEndpoint::interruptType::dataTx, 0); // IN (to host) transaction
        }
      }
      
      /* Acknowledge the flags nothing else owns. A blanket 0xFF here used to
       * clear TXINI for every endpoint on every pass, which queued a stray
       * zero-length packet on EP0 whenever its IN bank was free, and killed the
       * interrupt-driven continuation on bulk IN endpoints by clearing the very
       * flag the next packet waits on. Leaving the receive flags alone also
       * means a packet that arrived mid-pass re-interrupts rather than being
       * silently dropped.
       */
      USBHS->USBHS_DEVEPTICR[i]=SAMV71USB_EPT_ACK_MASK;
    }
  }      // Endpoint interrupts
  
}

samV71usbDevice::samV71usbDevice(samV71usbDevice::clockSource clkSrc) : usbDev() {
  uint8_t i;
  maxHardwareEndpoints=SAMUSBV71_MAX_EPS;  // Maximum number of endpoints supported by this hardware - used in usbDev.
  _samv71usb_usbHw=this;
  m_clkSrc=clkSrc;
  m_suspended=true;
  for (i=0;i<maxHardwareEndpoints;i++) epMgt[i]=nullptr;
}

bool samV71usbDevice::addEndpointToHardware(uint8_t idx, usbEndpoint *ep){
  uint8_t i;
  printf("Add endpoint to hardware\r\n");
  
  for (i=0;i<maxHardwareEndpoints;i++){
    if (epMgt[i]==nullptr){
      printf("Endpoint %i is free.\r\n",i);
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
  
  printf("Configure device mode\r\n");
  // Configure device mode and enable USB subsystem
  USBHS->USBHS_CTRL = USBHS_CTRL_UIMOD_DEVICE | USBHS_CTRL_USBE | USBHS_CTRL_VBUSHWC | USBHS_CTRL_FRZCLK;

  printf("Configuring clock\r\n");
  if (!configureClock()){
    printf("Failed to configure clock\r\n");
  }
  
  printf("Configuring USB subsystem\r\n");
  USBHS->USBHS_CTRL = USBHS_CTRL_UIMOD_DEVICE | USBHS_CTRL_USBE | USBHS_CTRL_VBUSHWC;
  
// Uncomment line below to allow USB to wake chip - fast startup mode register - DS pg 194
//  PMC->PMC_FSMR |= PMC_FSMR_USBAL;
   
  m_suspended=false;
  
// Enable interrupts
//   End of Reset and Endpoint 0

  USBHS->USBHS_DEVIER = 1<<3;
//  Set_bits(USBHS->USBHS_DEVIER, 1 << 3); // End Of Reset
//  Set_bits(USBHS->USBHS_DEVIER, 1 << 12); // Endpoint 0
  
//  Set_bits(USBHS->USBHS_DEVIER, 1 << 4);
//  USBHS->USBHS_DEVIER=0x3FF07F; // All interrupts except DMA

  USBHS->USBHS_DEVCTRL = 1 << 8; // Detach from bus.

  NVIC_ClearPendingIRQ(USBHS_IRQn);
  NVIC_SetPriority(USBHS_IRQn, 5);  // Level 5 copied from Atmel Start
  NVIC_EnableIRQ(USBHS_IRQn);
}

/*!
 * This function configures the clocks required for USB. It expects a 12MHz main crystal.
 */
bool samV71usbDevice::configureClock(){
  uint32_t pcr;
  uint16_t timeout;  
  PMC->PMC_WPMR  = 0x504D4300; // Unlock PMC registers - page 298

  printf("Start USB Peripheral clock\r\n");
  PMC->PMC_PCER1 = 1 << 2; // Enable PID34

  printf("Start UTMI PLL\r\n");
  // Set main crystal dependence
  //  - note if not using a 12 or 16MHz main crystal
  //    you'll have to use the PLLA clock which is a
  //    totally different clock setup.
  if (m_clkSrc==samV71usbDevice::clockSource::xtal12MHz) UTMI->UTMI_CKTRIM = 0; // 12MHz Base frequency
  if (m_clkSrc==samV71usbDevice::clockSource::xtal16MHz) UTMI->UTMI_CKTRIM = 1; // 16MHz Base frequency
  
  // Start UTMI_PLL for 480MHz operation (High speed USB)
  PMC->CKGR_UCKR  = CKGR_UCKR_UPLLCOUNT(3);
  PMC->CKGR_UCKR |= CKGR_UCKR_UPLLEN; // Enable
  
  PMC->PMC_WPMR  = 0x504D4301; // Lock PMC registers - page 298
    
//   printf("Status = 0x%x\r\n", PMC->PMC_SR);
  // Wait for UTMI PLL Lock Status
  timeout=65535;
  while ((PMC->PMC_SR & PMC_SR_LOCKU)==0)
  {
    if (timeout==0) return false;
    timeout--;
  }

  printf("UTMI Running\r\n");

// Wait for UTMI clock to be usable via USBHS
  timeout=65535;
  while ((USBHS->USBHS_SR & USBHS_SR_CLKUSABLE)==0)
  {
    if (timeout==0) return false;
    timeout--;
  }

  printf("UTMI Usable\r\n");
  
// USB_48M clock not required in high speed mode - uncomment for FS mode
//  printf("Enabling 48MHz USB Clock\r\n");
//  PMC->PMC_USB = 1; // | (9 << 8);
//  PMC->PMC_SCER = PMC_SCER_USBCLK;

  return true;
}

void samV71usbDevice::configurePins(){
}

void samV71usbDevice::attach(){
  USBHS->USBHS_DEVCTRL = 0;
}

void samV71usbDevice::hardwareExec(uint64_t millis){
//  if (USB->DEVICE.CTRLB.bit.DETACH==1) USB->DEVICE.CTRLB.bit.DETACH=0; // Attach to USB BUS
//  interruptHandler();
}

// Set device address on bus.
void samV71usbDevice::setAddress(uint8_t addr){
  printf("Set Address %u\r\n", addr);
  
  Set_bits(USBHS->USBHS_DEVCTRL, addr & 0x7F );
  Set_bits(USBHS->USBHS_DEVCTRL, 1 << 7 );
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
  m_inBufferBytes=0;
  m_inBufferSent=0;
  m_zlpPending=false;
  m_inAborted=false;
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
    case usbEndpoint::endpointSize::b1023: return 0x07; // actually 1024 on SAMV71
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
  uint16_t timeout;
  USBHS_DEVEPTCFG_t epCfg; epCfg.reg=0;

  disable();
  reset();    
  enable();
   
  printf("Configuring EP %u\r\n", m_epIdx);
  isWriting=false;
  
  epCfg.alloc  = 1; // Auto allocate memory
  epCfg.epsize = sizeCode(m_parent->size); // Endpoint size
  epCfg.epbk=0; // 1 Endpoint bank - for simplicity at present.
  if (m_parent->dir==usbEndpoint::endpointDirection::in)  epCfg.epdir=1;
  
  if (m_parent->type==usbEndpoint::endpointType::control){
    epCfg.epdir=0;
    epCfg.epbk=0; // Control endpoint must be single bank.
  }
  
  epCfg.nbtrans = 1; //One transaction per microframe (default)
  
  epCfg.eptype = typeCode(m_parent->type);

// Configure interrupts
  epIer.reg=0;
  if (m_parent->type==usbEndpoint::endpointType::control) epIer.rxSetup = 1;
//  if (m_parent->type==usbEndpoint::endpointDirection::out)     epIer.rxOut   = 1;
//  if (m_parent->type==usbEndpoint::endpointDirection::in)      epIer.txIn    = 1;

  USBHS->USBHS_DEVEPTCFG[m_epIdx]=epCfg.reg;
  USBHS->USBHS_DEVEPTIER[m_epIdx]=epIer.reg;
  
//  printf("CFG ISR %08lx\r\n", USBHS->USBHS_DEVEPTISR[m_epIdx]);
  
/* No need to wait and we'll assume it was OK.
  timeout=65535;  
  while ((USBHS->USBHS_DEVEPTISR[m_epIdx] & USBHS_DEVEPTISR_CFGOK)==0)
  {
    if (timeout==0) return;
    timeout--;
  }
*/  
//  
  printf("EP %u configured\r\n", m_epIdx);
}

void samV71usbEndpoint::reset(){
//  printf("Endpoint %u  reset\r\n", m_epIdx);
  Set_bits(USBHS->USBHS_DEVEPT, 1 << (m_epIdx+16) );
}  

void samV71usbEndpoint::disable(){
//  printf("Endpoint %u disable\r\n", m_epIdx);
  Clr_bits(USBHS->USBHS_DEVEPT, 1<<m_epIdx );
  Clr_bits(USBHS->USBHS_DEVIER, 1<<(12+m_epIdx) );
}

void samV71usbEndpoint::enable(){
//  printf("Endpoint %u enable\r\n", m_epIdx);
  Clr_bits(USBHS->USBHS_DEVEPT, 1<<(m_epIdx+16) );
  Set_bits(USBHS->USBHS_DEVEPT, 1<<m_epIdx );
  
  USBHS->USBHS_DEVEPTIER[m_epIdx]=epIer.reg;
  Set_bits(USBHS->USBHS_DEVIER, 1<<(12+m_epIdx) );
}

void samV71usbEndpoint::read(uint16_t msgSize){
  uint16_t i;
  uint32_t dat;

  volatile uint8_t *fifo = (uint8_t *) & endpoint_fifo_access(m_epIdx, 8);
  volatile uint8_t *dest = m_parent->outBuffer;
  
  for (i=0;i<msgSize;i++){
    m_parent->outBuffer[i] = *fifo++;
  }

#if SAMV71USB_DEBUG_IN
  printf("Read - %i - ", msgSize);
  for (i=0;i<msgSize;i++) printf("%02x ", m_parent->outBuffer[i]);
  printf("\r\n");
#endif

  readComplete();
}    

void samV71usbEndpoint::readComplete(){
  USBHS->USBHS_DEVEPTICR[m_epIdx] = (1 << 2) | (1 << 1); // Clear Setup flag and OUT packet received flag.

  /* Release the bank. Datasheet 38.5.2.11 states FIFOCON is irrelevant for
   * control endpoints and that software must never use them there; clearing
   * RXSTPI/RXOUTI above has already freed the bank in that case.
   */
  if (m_parent->type!=usbEndpoint::endpointType::control){
    USBHS->USBHS_DEVEPTIDR[m_epIdx] = USBHS_DEVEPTIDR_FIFOCONC;
  }
}

uint16_t samV71usbEndpoint::write(uint8_t *data, uint16_t nBytes){
  uint16_t packetSize=(uint16_t)m_parent->size;

  if (data!=nullptr) memcpy(m_parent->inBuffer, data, nBytes);

  m_inBufferBytes=nBytes;
  m_inBufferSent=0;

  /* Decide up front whether this transfer needs a terminating zero-length
   * packet. One is required when we are sending less than the host asked for
   * and the data is an exact multiple of the endpoint size, because there is
   * then no short packet to mark the end. Only mandated for control transfers;
   * for bulk it is protocol-specific and left to the caller.
   */
  m_zlpPending = (m_parent->type==usbEndpoint::endpointType::control)
              && ((nBytes % packetSize)==0)
              && (nBytes < m_parent->transferLength);

  return driveIN();
}

void samV71usbEndpoint::writeZLP(){
  m_inBufferBytes=0;
  m_inBufferSent=0;
  m_zlpPending=true;   // the zero-length packet is the whole transfer
  driveIN();
}

uint16_t samV71usbEndpoint::driveIN(){
  USBHS_DEVEPTIER_t ier;

  isWriting=true;
  m_inAborted=false;

  /* Control endpoints transfer synchronously.
   *
   * usbDev::deviceEndpoint::dataRecieved() may stall the endpoint on the way
   * out, and datasheet 38.5.2.10 states that while STALLRQ is set "all
   * following requests are discarded ... and handshaked with a STALL". The
   * whole transfer therefore has to be collected by the host before we return,
   * not merely queued - setAddress() likewise relies on the status ZLP having
   * gone out before it sets ADDEN. The SAMD21 driver waits on TRCPT1 for the
   * same reason.
   */
  if (m_parent->async){
    while (sendIN()==samV71usbEndpoint::inResult::morePending){ }

    // The last packet is still in the controller's hands - wait for it too.
    if (!m_inAborted) waitBankFree();

    isWriting=false;
    return m_inAborted ? 0 : m_inBufferSent;
  }

  /* Everything else is driven from the TXINI interrupt, so that only the ISR
   * ever touches the transfer state. TXINI is already set on a free bank, so
   * enabling the interrupt is enough to start the first packet.
   */
  ier.reg=0;
  ier.txIn=1;
  USBHS->USBHS_DEVEPTIER[m_epIdx]=ier.reg;
  return 0;
}

bool samV71usbEndpoint::interruptDriven(){
  return !m_parent->async;
}

bool samV71usbEndpoint::inTransferPending(){
  if (m_inAborted) return false;
  if (m_inBufferSent < m_inBufferBytes) return true;
  return m_zlpPending;
}

void samV71usbEndpoint::abortIN(const char *why){
  printf("EP %u - %s, transfer abandoned after %u of %u bytes\r\n",
         m_epIdx, why, m_inBufferSent, m_inBufferBytes);
  m_inAborted=true;
  m_zlpPending=false;
  isWriting=false;
}

bool samV71usbEndpoint::waitBankFree(){
  uint32_t timeout;
  USBHS_DEVEPTISR_t sts;

  /* A host may end a control read early by moving to the status stage, which
   * shows up as RXOUTI; a new SETUP supersedes the transfer outright. Datasheet
   * 38.5.2.12 notes that once the controller detects the status stage "all data
   * written by the CPU is lost and clearing TXINI has no effect", so give up
   * rather than spin for a bank that is never coming.
   */
  timeout=SAMV71USB_IN_TIMEOUT;
  while (true){
    sts.reg=USBHS->USBHS_DEVEPTISR[m_epIdx];

    if (sts.rxOut==1 || sts.rxSetup==1){
      // Host has moved on. The core will answer whatever it asked for next.
      m_inAborted=true;
      m_zlpPending=false;
      isWriting=false;
      return false;
    }
    if (sts.txIn==1 && sts.nBusyBanks==0) return true;
    if (timeout==0){
      abortIN("IN bank busy");
      return false;
    }
    timeout--;
  }
}

samV71usbEndpoint::inResult samV71usbEndpoint::sendIN(){
  uint16_t i, chunk;
  uint16_t packetSize=(uint16_t)m_parent->size;
  USBHS_DEVEPTISR_t sts;

  if (!inTransferPending()) return m_inAborted ? samV71usbEndpoint::inResult::aborted
                                               : samV71usbEndpoint::inResult::complete;

  /* One packet's worth, or whatever is left of the data. When only the
   * terminating ZLP remains this is zero, which is exactly what we want.
   */
  chunk = m_inBufferBytes - m_inBufferSent;
  if (chunk > packetSize) chunk = packetSize;

  if (!waitBankFree()) return samV71usbEndpoint::inResult::aborted;

#if SAMV71USB_DEBUG_IN
  printf("Send - %u of %u - ", chunk, m_inBufferBytes);
  for (i=0;i<chunk;i++) printf("%02x ", m_parent->inBuffer[m_inBufferSent+i]);
  printf("\r\n");
#endif

  // Write to hardware endpoint buffer.
  volatile uint8_t *fifo = (uint8_t *) & endpoint_fifo_access(m_epIdx, 8);

  for (i=0;i<chunk;i++){
    *fifo++ = m_parent->inBuffer[m_inBufferSent+i];
  }

  sts.reg=USBHS->USBHS_DEVEPTISR[m_epIdx];
  if (sts.byteCount != chunk){
    abortIN("incorrect number of bytes in FIFO");
    return samV71usbEndpoint::inResult::aborted;
  }

  /* Account for the packet before handing the bank over. Once the bank is
   * released the host can collect it and raise TXINI immediately, and on an
   * interrupt-driven endpoint that ISR would otherwise re-read stale state and
   * send the same bytes twice.
   */
  m_inBufferSent += chunk;
  if (chunk < packetSize) m_zlpPending=false; // A short packet ends the transfer.

  /* Acknowledge TXINI. Datasheet 38.5.2.12: "TXINI is always cleared before
   * clearing FIFOCON". On a control endpoint this alone releases the bank.
   */
  USBHS->USBHS_DEVEPTICR[m_epIdx] = USBHS_DEVEPTICR_TXINIC;

  /* Hand the bank to the controller. Datasheet 38.5.2.11 notes FIFOCON is
   * irrelevant for control endpoints and must never be used on them, but for
   * bulk/interrupt/isochronous IN it is what actually starts the transfer.
   */
  if (m_parent->type!=usbEndpoint::endpointType::control){
    USBHS->USBHS_DEVEPTIDR[m_epIdx] = USBHS_DEVEPTIDR_FIFOCONC;
  }

  return inTransferPending() ? samV71usbEndpoint::inResult::morePending
                             : samV71usbEndpoint::inResult::complete;
}

void samV71usbEndpoint::writeStall(){
  USBHS->USBHS_DEVEPTIER[m_epIdx] = 1 << 19;
}
