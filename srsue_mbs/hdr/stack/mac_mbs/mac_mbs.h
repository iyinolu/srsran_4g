/**
 * Copyright 2013-2023 Software Radio Systems Limited
 *
 * This file is part of srsRAN.
 *
 * srsRAN is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License as
 * published by the Free Software Foundation, either version 3 of
 * the License, or (at your option) any later version.
 *
 * srsRAN is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Affero General Public License for more details.
 *
 * A copy of the GNU Affero General Public License can be found in
 * the LICENSE file in the top-level directory of this distribution
 * and at http://www.gnu.org/licenses/.
 *
 */

#ifndef SRSUE_MBS_MAC_MBS_H
#define SRSUE_MBS_MAC_MBS_H

#include "srsran/common/buffer_pool.h"
#include "srsran/common/logger.h"
#include "srsran/common/mac_pcap.h"
#include "srsran/common/timers.h"
#include "srsran/interfaces/ue_interfaces.h"
#include "srsran/mac/mac_nr_pdu.h"

namespace srsue_mbs {

/**
 * @brief MAC MBS Arguments
 */
struct mac_mbs_args_t {
  std::string              pcap_filename;
  bool                     pcap_enable;
  
  // MBS specific parameters
  uint32_t                 mbs_rnti;      // MBS-RNTI for group identification
  uint32_t                 g_rnti;        // G-RNTI for multicast
  uint8_t                  drb_config;    // DRB configuration for MBS
  
  // Scheduling parameters
  uint32_t                 sched_request_config;
  uint32_t                 bsr_config;
  uint32_t                 phr_config;
};

/**
 * @brief MBS Logical Channel Configuration
 */
struct mbs_lch_cfg_t {
  uint8_t                  lcid;
  uint32_t                 tmgi;         // Associated TMGI
  uint8_t                  priority;
  uint32_t                 bucket_size;
  uint32_t                 token_rate;
  bool                     active;
};

/**
 * @brief MBS MAC Statistics
 */
struct mbs_mac_metrics_t {
  uint32_t                 nof_mbs_pdus_rx;
  uint32_t                 nof_mbs_bytes_rx;
  uint32_t                 nof_mbs_pdu_errors;
  uint32_t                 nof_mbs_sessions_active;
  double                   mbs_throughput_bps;
  double                   mbs_bler;        // Block Error Rate
};

/**
 * @brief MAC MBS Interface
 */
class mac_mbs_interface
{
public:
  virtual ~mac_mbs_interface() = default;
  
  // Configuration
  virtual int  setup_mbs_lcid(uint8_t lcid, const mbs_lch_cfg_t& cfg) = 0;
  virtual void release_mbs_lcid(uint8_t lcid) = 0;
  
  // Data handling
  virtual void handle_mbs_pdu(uint8_t* payload, uint32_t nof_bytes, uint32_t tti) = 0;
  virtual void push_mbs_pdu(uint8_t lcid, srsran::unique_byte_buffer_t pdu) = 0;
  
  // Status and metrics
  virtual void get_metrics(mbs_mac_metrics_t& m) = 0;
  virtual bool is_mbs_lcid_active(uint8_t lcid) = 0;
};

/**
 * @brief MAC MBS Implementation for 3GPP Release 17
 * 
 * Handles:
 * - MBS PDU reception and processing
 * - G-RNTI based multicast scheduling
 * - MBS logical channel management
 * - QoS handling for MBS data flows
 */
class mac_mbs : public mac_mbs_interface
{
public:
  mac_mbs(srsran::task_scheduler* task_sched_);
  ~mac_mbs();
  
  // Initialization
  int  init(const mac_mbs_args_t& args_);
  void stop();
  
  // mac_mbs_interface
  int  setup_mbs_lcid(uint8_t lcid, const mbs_lch_cfg_t& cfg) override;
  void release_mbs_lcid(uint8_t lcid) override;
  
  void handle_mbs_pdu(uint8_t* payload, uint32_t nof_bytes, uint32_t tti) override;
  void push_mbs_pdu(uint8_t lcid, srsran::unique_byte_buffer_t pdu) override;
  
  void get_metrics(mbs_mac_metrics_t& m) override;
  bool is_mbs_lcid_active(uint8_t lcid) override;
  
  // DL processing
  void process_mbs_dl_pdu(uint8_t* payload, uint32_t nof_bytes, uint32_t tti);
  void decode_mbs_mac_ce(srsran::mac_nr_sch_subpdu& subpdu);
  
  // Configuration updates
  void update_mbs_config(uint32_t mbs_rnti, uint32_t g_rnti);
  void set_mbs_drb_config(uint8_t drb_id, const mbs_lch_cfg_t& cfg);
  
private:
  // Logger and task scheduler
  srsran::logger*                   logger;
  srsran::task_scheduler*           task_sched;
  
  // Configuration
  mac_mbs_args_t                    args;
  
  // MBS State
  std::map<uint8_t, mbs_lch_cfg_t>  mbs_lchs;         // MBS logical channels
  uint32_t                          mbs_rnti;         // Current MBS-RNTI
  uint32_t                          g_rnti;           // Current G-RNTI
  
  // PDU handling
  srsran::mac_nr_sch_pdu            mbs_pdu_decoder;
  srsran::unique_byte_buffer_t      mbs_pdu_buffer;
  
  // Metrics and statistics
  mbs_mac_metrics_t                 metrics;
  std::chrono::steady_clock::time_point last_metrics_time;
  
  // PCAP
  std::unique_ptr<srsran::mac_pcap> pcap;
  
  // Internal functions
  void handle_mbs_sdu(uint8_t lcid, uint8_t* payload, uint32_t nof_bytes);
  void update_mbs_metrics(uint32_t nof_bytes, bool crc_ok);
  void reset_mbs_metrics();
  
  // QoS and scheduling
  void apply_mbs_qos_config(uint8_t lcid);
  bool check_mbs_scheduling_conditions();
};

} // namespace srsue_mbs

#endif // SRSUE_MBS_MAC_MBS_H
