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

#ifndef SRSUE_MBS_H
#define SRSUE_MBS_H

#include "srsran/common/buffer_pool.h"
#include "srsran/common/logger.h"
#include "srsran/common/stack_procedure.h"
#include "srsran/interfaces/radio_interfaces.h"
#include "srsran/interfaces/ue_interfaces.h"
#include "srsran/radio/radio.h"

#include "stack/rrc_mbs/rrc_mbs.h"
#include "stack/mac_mbs/mac_mbs.h"
#include "phy/phy_mbs.h"

namespace srsue_mbs {

/**
 * @brief Arguments for 5G MBS UE configuration
 * 
 * Based on 3GPP TS 38.331 Release 17 specifications
 */
struct ue_mbs_args_t {
  // RF Configuration
  srsran::rf_args_t        rf;
  
  // PHY Configuration for MBS
  phy_mbs_args_t           phy;
  
  // MAC Configuration for MBS
  mac_mbs_args_t           mac;
  
  // RRC Configuration for MBS
  rrc_mbs_args_t           rrc;
  
  // General Configuration
  std::string              log_level;
  std::string              log_filename;
  std::string              pcap_filename;
  bool                     enable_pcap;
  
  // MBS Specific Configuration
  uint32_t                 mbs_service_id;
  uint32_t                 mbs_session_id;
  std::string              mbs_ip_multicast;
  uint16_t                 mbs_port;
  
  // NR Carrier Configuration
  uint32_t                 dl_arfcn;
  uint32_t                 band;
  double                   srate_hz;
  uint32_t                 nof_antennas;
};

/**
 * @brief 5G MBS UE Implementation
 * 
 * Implements basic 5G NR Release 17 MBS UE functionality for:
 * - MBS session reception
 * - Multicast/Broadcast traffic decoding
 * - PTM (Point-to-Multipoint) data reception
 */
class ue_mbs : public ue_mbs_interface
{
public:
  ue_mbs();
  ~ue_mbs();
  
  // Initialization and teardown
  int  init(const ue_mbs_args_t& args_);
  void stop();
  
  // Main run function
  void run_mbs();
  
  // MBS session management
  bool start_mbs_session(uint32_t service_id, uint32_t session_id);
  void stop_mbs_session();
  
  // Data reception callbacks
  void handle_mbs_data(uint8_t* payload, uint32_t nof_bytes);
  
  // Metrics and status
  void get_metrics(ue_mbs_metrics_t& m);
  
private:
  // Logger
  srsran::logger_stdout    logger;
  
  // Configuration
  ue_mbs_args_t            args;
  bool                     started;
  
  // Main components
  std::unique_ptr<srsran::radio>     radio;
  std::unique_ptr<phy_mbs>           phy;
  std::unique_ptr<mac_mbs>           mac;
  std::unique_ptr<rrc_mbs>           rrc;
  
  // Task scheduler
  srsran::task_scheduler             task_sched;
  
  // Buffer pools
  srsran::byte_buffer_pool           pool;
  
  // Internal methods
  int init_radio();
  int init_phy();
  int init_stack();
  
  void setup_mbs_bearer();
  void process_mbs_sib();
  
  // Metrics
  ue_mbs_metrics_t                   metrics;
};

} // namespace srsue_mbs

#endif // SRSUE_MBS_H
