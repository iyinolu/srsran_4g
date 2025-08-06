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

#ifndef SRSUE_MBS_RRC_MBS_H
#define SRSUE_MBS_RRC_MBS_H

#include "srsran/asn1/rrc_nr.h"
#include "srsran/common/buffer_pool.h"
#include "srsran/common/logger.h"
#include "srsran/common/stack_procedure.h"
#include "srsran/interfaces/ue_interfaces.h"

namespace srsue_mbs {

/**
 * @brief RRC Arguments for MBS functionality
 */
struct rrc_mbs_args_t {
  std::string              ue_category_dl;
  std::string              ue_category_ul;
  uint32_t                 release;
  uint32_t                 feature_group;
  
  // MBS specific parameters
  std::vector<uint32_t>    mbs_service_list;
  uint32_t                 mbs_priority;
  bool                     mbs_rohc_enable;
};

/**
 * @brief MBS Session Information based on 3GPP TS 38.331
 */
struct mbs_session_info_t {
  uint32_t                 tmgi;          // Temporary Mobile Group Identity
  uint32_t                 service_id;    // MBS Service ID
  uint32_t                 session_id;    // MBS Session ID (optional)
  uint32_t                 area_id;       // MBS Area ID
  
  // QoS parameters
  uint8_t                  qos_flow_id;
  uint8_t                  arp;           // Allocation and Retention Priority
  uint32_t                 gbr_ul;        // Guaranteed Bit Rate UL
  uint32_t                 gbr_dl;        // Guaranteed Bit Rate DL
  uint32_t                 mbr_ul;        // Maximum Bit Rate UL
  uint32_t                 mbr_dl;        // Maximum Bit Rate DL
  
  // Multicast address
  std::string              mcast_addr;
  uint16_t                 mcast_port;
  
  bool                     active;
};

/**
 * @brief MBS Configuration Information
 */
struct mbs_cfg_t {
  uint32_t                 mbs_area_id;
  std::vector<uint32_t>    session_list;
  uint8_t                  mcch_config;     // MCCH configuration
  uint8_t                  mtch_config;     // MTCH configuration
  uint16_t                 notification_config; // Notification configuration
};

/**
 * @brief RRC MBS Interface
 */
class rrc_mbs_interface
{
public:
  virtual ~rrc_mbs_interface() = default;
  
  // MBS session management
  virtual bool start_mbs_reception(uint32_t service_id) = 0;
  virtual void stop_mbs_reception(uint32_t service_id) = 0;
  virtual void stop_all_mbs_sessions() = 0;
  
  // Configuration
  virtual void handle_mbs_sib(const asn1::rrc_nr::sib_type13_r17_s& sib13) = 0;
  virtual void handle_mcch_message(srsran::unique_byte_buffer_t pdu) = 0;
  
  // Status
  virtual bool is_mbs_session_active(uint32_t service_id) = 0;
  virtual void get_active_sessions(std::vector<mbs_session_info_t>& sessions) = 0;
};

/**
 * @brief RRC MBS Implementation for 3GPP Release 17
 * 
 * Handles:
 * - SIB13 (MBS system information) reception and processing
 * - MCCH (Multicast Control Channel) message handling
 * - MBS session establishment and management
 * - Notification procedures for MBS
 */
class rrc_mbs : public rrc_mbs_interface
{
public:
  rrc_mbs(srsran::task_scheduler* task_sched_);
  ~rrc_mbs();
  
  // Initialization
  int  init(const rrc_mbs_args_t& args_);
  void stop();
  
  // rrc_mbs_interface
  bool start_mbs_reception(uint32_t service_id) override;
  void stop_mbs_reception(uint32_t service_id) override;
  void stop_all_mbs_sessions() override;
  
  void handle_mbs_sib(const asn1::rrc_nr::sib_type13_r17_s& sib13) override;
  void handle_mcch_message(srsran::unique_byte_buffer_t pdu) override;
  
  bool is_mbs_session_active(uint32_t service_id) override;
  void get_active_sessions(std::vector<mbs_session_info_t>& sessions) override;
  
  // Internal procedures
  void process_mbs_system_info();
  void setup_mbs_bearer(const mbs_session_info_t& session);
  void release_mbs_bearer(uint32_t service_id);
  
private:
  // Logger
  srsran::logger*                   logger;
  srsran::task_scheduler*           task_sched;
  
  // Configuration
  rrc_mbs_args_t                    args;
  
  // MBS State
  std::map<uint32_t, mbs_session_info_t> active_sessions;
  mbs_cfg_t                         mbs_cfg;
  bool                              mbs_enabled;
  
  // System Information
  asn1::rrc_nr::sib_type13_r17_s    sib13;
  bool                              has_sib13;
  
  // Internal functions
  void decode_mcch_message(const uint8_t* payload, uint32_t len);
  void parse_mbs_session_info_list(const asn1::rrc_nr::mbs_session_info_list_r17_l& list);
  void configure_mbs_bearer(const mbs_session_info_t& session);
  
  // Procedures
  srsran::proc_t<class mbs_session_setup_proc> mbs_session_setup_proc;
  srsran::proc_t<class mbs_session_release_proc> mbs_session_release_proc;
};

} // namespace srsue_mbs

#endif // SRSUE_MBS_RRC_MBS_H
