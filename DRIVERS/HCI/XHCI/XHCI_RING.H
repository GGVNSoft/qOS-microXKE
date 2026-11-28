#pragma once
#include "TYPES.H"

typedef struct {
    u64 param;
    u32 status;
    u32 control;
} __packed TRB;

 
#define TRB_NORMAL          1
#define TRB_SETUP           2
#define TRB_DATA            3
#define TRB_STATUS          4
#define TRB_LINK            6
#define TRB_ENABLE_SLOT     9
#define TRB_ADDRESS_DEVICE 11
#define TRB_CONFIGURE_EP   12
#define TRB_TRANSFER_EVENT 32
#define TRB_CMD_COMPLETION 33

 
#define XHCI_CC_SUCCESS        1
#define XHCI_CC_USB_TX_ERROR   4
#define XHCI_CC_PARAM_ERROR    5
#define XHCI_CC_SLOT_NOT_ON   17

 
#define DCBAA_SIZE     64
#define CMD_RING_TRBS  256
#define EVT_RING_TRBS  256
#define EP0_RING_TRBS  16

 
int  xhci_rings_init(void);
void xhci_rings_dump(void);

int  xhci_enable_slot(u8 *slot_id);
int  xhci_address_device(u8 slot_id, u8 port_id, u8 speed);
int  xhci_get_device_descriptor(u8 slot_id, u8 *buf, u16 len);
int  xhci_get_config_descriptor(u8 slot_id, u8 *buf, u16 len);
int  xhci_set_configuration(u8 slot_id, u8 config_value);
int  xhci_ep0_no_data(u8 slot_id, u8 *setup);
int  xhci_configure_endpoint_in(u8 slot_id, u8 dci, u8 ep_type,
                                u16 maxpacket, void *ring_ptr, u8 interval);

int  xhci_wait_event(TRB *out);
int  xhci_poll_event(TRB *out);

void xhci_scan_ports(void);
void xhci_dump_event(TRB *evt);
u32  xhci_op_base(void);

extern u16 xhci_scan_ports_result;