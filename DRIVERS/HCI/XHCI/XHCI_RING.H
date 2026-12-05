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
#define TRB_DISABLE_SLOT  10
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
int  xhci_disable_slot(u8 slot_id);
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
u32  xhci_portsc(u8 port);

extern u16 xhci_scan_ports_result;
int  xhci_wait_event_for(u8 slot, u8 dci, u8 type, TRB *out);
int  xhci_wait_event_trb(u8 slot, u8 dci, u64 trb_addr, TRB *out);
int  xhci_wait_event_trb2(u8 slot, u8 dci, u64 a, u64 b, TRB *out);
int  xhci_wait_event_param(u8 type, u64 trb_addr, TRB *out);
int  xhci_configure_bulk(u8 slot_id, u8 in_dci, u16 in_mps, void *in_ring, u8 out_dci, u16 out_mps, void *out_ring);
int  xhci_bulk_transfer(u8 slot_id, u8 dci, void *buf, u32 len, int dir_in, TRB *ring, u32 ring_trbs, u32 *idx, u8 *cycle);
#define TRB_BULK_RING_TRBS 64