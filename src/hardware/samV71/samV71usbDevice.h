#define SAMUSBV71_MAX_EPS 10

#ifndef SAMV71USBDEVICE_H_
#define SAMV71USBDEVICE_H_
#include <stdalign.h>
#include <sam.h>
#include "../../core/usbDev.h"
#include "../../core/usbEndpoint.h"
#include "samV71usbDeviceTypes.h"

//! Interrupt vector for the USB high-speed controller. Declared with C
//! linkage so the friend declaration below matches the definition; the
//! handler needs access to samV71usbDevice::interruptHandler().
extern "C" void USBHS_Handler();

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
    
    void reset();
    void disable();
    void enable();
    
    //! Send one packet of the transfer set up by write() or writeZLP().
    //! \return true if further packets remain for this transfer.
    bool sendIN();
    //! \return true if sendIN() still has data or a terminating ZLP to send.
    bool inTransferPending();
    
  private:
    //! Push packets for the current transfer. Synchronous for endpoints marked
    //! async (control endpoints), which must complete before returning to
    //! usbDev::deviceEndpoint::dataRecieved(); otherwise the first packet is
    //! sent here and the rest follow from the TXINI interrupt.
    uint16_t driveIN();

    uint8_t m_epIdx;
    uint16_t m_inBufferBytes; ///< Total bytes to send for the current transfer.
    uint16_t m_inBufferSent;  ///< Bytes of it already handed to the controller.
    bool m_zlpPending;        ///< Transfer still needs a terminating zero-length packet.
    USBHS_DEVEPTIER_t epIer;
};


class samV71usbDevice : public usbDev
{
  friend void ::USBHS_Handler();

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
    bool m_suspended;
  
    bool configureClock();
    void configurePins();
    bool addEndpointToHardware(uint8_t idx, usbEndpoint *ep);
    void readComplete(uint8_t dEp, uint8_t bnk);

    void interruptHandler();
    void configureEndpoint(uint8_t idx);

    samV71usbEndpoint *epMgt[SAMUSBV71_MAX_EPS]; // Pointers to hardware endpoints to simplify configuration after USB Reset.
    
    samV71usbDevice::clockSource m_clkSrc;
};

#endif /* SAMV71USBDEVICE_H_ */
