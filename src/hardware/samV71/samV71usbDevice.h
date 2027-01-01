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
    
    //! Outcome of one call to sendIN().
    enum class inResult : uint8_t {
      complete=0,   ///< Nothing further to send for this transfer.
      morePending,  ///< At least one more packet (or the terminating ZLP) to go.
      aborted       ///< Transfer gave up; isWriting has been cleared.
    };

    //! Send one packet of the transfer set up by write() or writeZLP().
    samV71usbEndpoint::inResult sendIN();
    //! \return true if sendIN() still has data or a terminating ZLP to send.
    bool inTransferPending();
    //! \return true when IN transfers on this endpoint are driven from the
    //! TXINI interrupt rather than completed synchronously inside write().
    bool interruptDriven();
    
  private:
    //! Push packets for the current transfer. Endpoints marked async (control
    //! endpoints) complete synchronously, because they must be on the wire
    //! before usbDev::deviceEndpoint::dataRecieved() returns and possibly
    //! stalls. Everything else is driven from the TXINI interrupt.
    uint16_t driveIN();
    //! Spin until the endpoint's bank can be written, or the transfer has to be
    //! given up. \return false if the transfer was abandoned.
    bool waitBankFree();
    //! Give up on the current transfer and clear isWriting.
    void abortIN(const char *why);

    uint8_t m_epIdx;
    uint16_t m_inBufferBytes; ///< Total bytes to send for the current transfer.
    uint16_t m_inBufferSent;  ///< Bytes of it actually handed to the controller.
    bool m_zlpPending;        ///< Transfer still needs a terminating zero-length packet.
    bool m_inAborted;         ///< Current transfer was given up part way.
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
