/* -----------------------------------------------------------------------
 * GGPO.net (http://ggpo.net)  -  Copyright 2009 GroundStorm Studios, LLC.
 *
 * Use of this software is governed by the MIT license that can be found
 * in the LICENSE file.
 */

#ifndef _UDP_MSG_H
#define _UDP_MSG_H

#include "ggponet.h"      /* GGPO_PREDICTION_BALANCE */
#if GGPO_PORTABLE_WIRE
#include <string.h>
#endif

#define MAX_COMPRESSED_BITS       4096
#define UDP_MSG_MAX_PLAYERS          4
#define MAX_CHAT_LENGTH          120
#pragma pack(push, 1)

struct UdpMsg
{
   enum MsgType {
      Invalid       = 0,
      SyncRequest   = 1,
      SyncReply     = 2,
      Input         = 3,
      QualityReport = 4,
      QualityReply  = 5,
      KeepAlive     = 6,
      InputAck      = 7,
      Chat          = 8,
   };

   struct connect_status {
      unsigned int   disconnected:1;
      int            last_frame:31;
   };

   struct {
      uint16         magic;
      uint16         sequence_number;
      uint8          type;            /* packet type */
      /* OpenSWOS: a keyed checksum of the whole packet, computed with this
       * field zero (Udp::PacketMac). A packet whose checksum does not match is
       * dropped before anything reads it -- see UdpProtocol::OnMsg. */
      uint32         mac;
   } hdr;
   union {
      struct {
         uint32      random_request;  /* please reply back with this random data */
         uint16      remote_magic;
         uint8       remote_endpoint;
         uint8       remote_inputDelay;
      } sync_request;
      
      struct {
         uint32      random_reply;    /* OK, here's your random data back */
      } sync_reply;
      
      struct {
         int8        frame_advantage; /* what's the other guy's frame advantage? */
         uint32      ping;
#if GGPO_PREDICTION_BALANCE
         /* prediction_balance.h: the sender's average prediction depth, in
          * hundredths of a frame, over the PredictionBalance::WINDOW frames
          * ending at prediction_frame.  prediction_frame < 0: none yet. */
         int32       prediction_frame;
         uint16      prediction_depth;
#endif
      } quality_report;
      
      struct {
         uint32      pong;
      } quality_reply;

      struct {
         connect_status    peer_connect_status[UDP_MSG_MAX_PLAYERS];

         uint32            start_frame;

         int               disconnect_requested:1;
         int               ack_frame:31;

         uint16            num_bits;
         uint16            checksum16;
         uint8             input_size; // XXX: shouldn't be in every single packet!
         uint8             bits[MAX_COMPRESSED_BITS]; /* must be last */
      } input;

      struct {
         int               ack_frame:31;
      } input_ack;
      struct {
          char msg[MAX_CHAT_LENGTH];
      } chat;
   } u;

public:
   int PacketSize() {
      return sizeof(hdr) + PayloadSize();
   }

   /* OpenSWOS: is `len` bytes exactly the packet this header describes? Checked
    * BEFORE PacketSize is trusted: an unknown type would reach the ASSERT below, and
    * a num_bits off the wire could claim more input than the datagram holds. */
   bool SizeIsValid(int len) {
      if (len < (int)sizeof(hdr))
         return false;
      switch (hdr.type) {
      case SyncRequest: case SyncReply: case QualityReport: case QualityReply:
      case InputAck: case Chat: case KeepAlive:
         break;
      case Input:
         if (len < (int)sizeof(hdr) + (int)((char *)&u.input.bits - (char *)&u.input))
            return false;
         if (u.input.num_bits > MAX_COMPRESSED_BITS)
            return false;
         break;
      default:
         return false;
      }
      return PacketSize() == len;
   }

   int PayloadSize() {
      int size;

      switch (hdr.type) {
      case SyncRequest:   return sizeof(u.sync_request);
      case SyncReply:     return sizeof(u.sync_reply);
      case QualityReport: return sizeof(u.quality_report);
      case QualityReply:  return sizeof(u.quality_reply);
      case InputAck:      return sizeof(u.input_ack);
      case Chat:           return MAX_CHAT_LENGTH;
      case KeepAlive:     return 0;
      case Input:
         size = (int)((char *)&u.input.bits - (char *)&u.input);
         size += (u.input.num_bits + 7) / 8;
         return size;
      }
   
      ASSERT(false);
      return 0;
   }

#if GGPO_PORTABLE_WIRE
   /* OpenSWOS: the packet on the wire is LITTLE-endian, the byte order the PC builds have always
    * sent (so an Amiga build and an older PC build agree), and the bitfields are written by
    * their values, which is how GCC on x86 lays them out.
    * Serialize writes `out` (returns its length); Parse reads one packet into this struct
    * (false if the bytes are not a packet of the type they claim). The checksum is Udp's. */
   static void PutU16(uint8 *p, uint32 v) { p[0] = (uint8)v; p[1] = (uint8)(v >> 8); }
   static void PutU32(uint8 *p, uint32 v) { PutU16(p, v & 0xFFFF); PutU16(p + 2, v >> 16); }
   static uint16 GetU16(const uint8 *p) { return (uint16)(p[0] | (p[1] << 8)); }
   static uint32 GetU32(const uint8 *p) { return GetU16(p) | ((uint32)GetU16(p + 2) << 16); }

   int Serialize(uint8 *o) {
      uint8 *p = o + 9;
      PutU16(o, hdr.magic); PutU16(o + 2, hdr.sequence_number); o[4] = hdr.type; PutU32(o + 5, hdr.mac);
      switch (hdr.type) {
      case SyncRequest:
         PutU32(p, u.sync_request.random_request); PutU16(p + 4, u.sync_request.remote_magic);
         p[6] = u.sync_request.remote_endpoint; p[7] = u.sync_request.remote_inputDelay;
         return 9 + 8;
      case SyncReply:
         PutU32(p, u.sync_reply.random_reply);
         return 9 + 4;
      case QualityReport: {
         int n = 5;
         p[0] = (uint8)u.quality_report.frame_advantage;
         PutU32(p + 1, u.quality_report.ping);
#if GGPO_PREDICTION_BALANCE
         PutU32(p + 5, (uint32)u.quality_report.prediction_frame);
         PutU16(p + 9, u.quality_report.prediction_depth);
         n = 11;
#endif
         return 9 + n;
      }
      case QualityReply:
         PutU32(p, u.quality_reply.pong);
         return 9 + 4;
      case InputAck:
         PutU32(p, (uint32)u.input_ack.ack_frame & 0x7FFFFFFFu);
         return 9 + 4;
      case Chat:
         memcpy(p, u.chat.msg, MAX_CHAT_LENGTH);
         return 9 + MAX_CHAT_LENGTH;
      case KeepAlive:
         return 9;
      case Input: {
         int nb = (u.input.num_bits + 7) / 8;
         for (int i = 0; i < UDP_MSG_MAX_PLAYERS; i++)
            PutU32(p + 4 * i, (((uint32)u.input.peer_connect_status[i].last_frame & 0x7FFFFFFFu) << 1) |
                              (u.input.peer_connect_status[i].disconnected & 1));
         PutU32(p + 16, u.input.start_frame);
         PutU32(p + 20, (((uint32)u.input.ack_frame & 0x7FFFFFFFu) << 1) | (u.input.disconnect_requested & 1));
         PutU16(p + 24, u.input.num_bits);
         PutU16(p + 26, u.input.checksum16);
         p[28] = u.input.input_size;
         memcpy(p + 29, u.input.bits, nb);
         return 9 + 29 + nb;
      }
      }
      return 0;
   }

   bool Parse(const uint8 *in, int len) {
      if (len < 9)
         return false;
      hdr.magic = GetU16(in); hdr.sequence_number = GetU16(in + 2); hdr.type = in[4]; hdr.mac = GetU32(in + 5);
      const uint8 *p = in + 9;
      int avail = len - 9;
      switch (hdr.type) {
      case SyncRequest:
         if (avail != 8) return false;
         u.sync_request.random_request = GetU32(p); u.sync_request.remote_magic = GetU16(p + 4);
         u.sync_request.remote_endpoint = p[6]; u.sync_request.remote_inputDelay = p[7];
         return true;
      case SyncReply:
         if (avail != 4) return false;
         u.sync_reply.random_reply = GetU32(p);
         return true;
      case QualityReport: {
         int n = 5;
#if GGPO_PREDICTION_BALANCE
         n = 11;
#endif
         if (avail != n) return false;
         u.quality_report.frame_advantage = (int8)p[0];
         u.quality_report.ping = GetU32(p + 1);
#if GGPO_PREDICTION_BALANCE
         u.quality_report.prediction_frame = (int32)GetU32(p + 5);
         u.quality_report.prediction_depth = GetU16(p + 9);
#endif
         return true;
      }
      case QualityReply:
         if (avail != 4) return false;
         u.quality_reply.pong = GetU32(p);
         return true;
      case InputAck:
         if (avail != 4) return false;
         u.input_ack.ack_frame = (int32)(GetU32(p) << 1) >> 1;
         return true;
      case Chat:
         if (avail != MAX_CHAT_LENGTH) return false;
         memcpy(u.chat.msg, p, MAX_CHAT_LENGTH);
         return true;
      case KeepAlive:
         return avail == 0;
      case Input: {
         if (avail < 29) return false;
         for (int i = 0; i < UDP_MSG_MAX_PLAYERS; i++) {
            uint32 v = GetU32(p + 4 * i);
            u.input.peer_connect_status[i].disconnected = v & 1;
            u.input.peer_connect_status[i].last_frame = (int32)v >> 1;
         }
         u.input.start_frame = GetU32(p + 16);
         uint32 v = GetU32(p + 20);
         u.input.disconnect_requested = v & 1;
         u.input.ack_frame = (int32)v >> 1;
         u.input.num_bits = GetU16(p + 24);
         if (u.input.num_bits > MAX_COMPRESSED_BITS) return false;
         u.input.checksum16 = GetU16(p + 26);
         u.input.input_size = p[28];
         int nb = (u.input.num_bits + 7) / 8;
         if (avail != 29 + nb) return false;
         memcpy(u.input.bits, p + 29, nb);
         return true;
      }
      }
      return false;
   }

#endif /* GGPO_PORTABLE_WIRE */

   UdpMsg(MsgType t) { hdr.type = (uint8)t; }
};

#pragma pack(pop)

#endif   
