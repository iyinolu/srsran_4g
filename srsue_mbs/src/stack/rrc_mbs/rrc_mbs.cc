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

#include "../../hdr/stack/rrc_mbs/rrc_mbs.h"
#include "srsran/asn1/rrc_nr.h"
#include "srsran/common/standard_streams.h"

namespace srsue_mbs {

rrc_mbs::rrc_mbs(srslog::basic_logger& logger) :
  logger(logger),
  state(RRC_MBS_STATE_IDLE),
  task_sched_ptr(nullptr),
  phy_ptr(nullptr),
  mac_ptr(nullptr),
  pdcp_ptr(nullptr),
  current_cell(),
  serving_cell_configured(false),
  mbs_sessions_configured(false)
{
  // Initialize MBS session map
  mbs_sessions.clear();
}

rrc_mbs::~rrc_mbs()
{
  stop();
}

int rrc_mbs::init(const rrc_mbs_cfg_t& cfg, 
                  srsran::task_sched_handle* task_sched,
                  phy_interface_rrc* phy,
                  mac_interface_rrc* mac,
                  pdcp_interface_rrc* pdcp)
{
  cfg_ = cfg;
  task_sched_ptr = task_sched;
  phy_ptr = phy;
  mac_ptr = mac;
  pdcp_ptr = pdcp;
  
  logger.info("RRC MBS initialized");
  return SRSRAN_SUCCESS;
}

void rrc_mbs::stop()
{
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  // Stop all MBS sessions
  for (auto& session : mbs_sessions) {
    session.second.active = false;
  }
  mbs_sessions.clear();
  
  state = RRC_MBS_STATE_IDLE;
  logger.info("RRC MBS stopped");
}

void rrc_mbs::run_tti()
{
  // Process pending MBS messages
  process_mbs_messages();
  
  // Update MBS session status
  update_mbs_sessions();
}

int rrc_mbs::cell_search()
{
  logger.info("Starting cell search for MBS");
  
  if (!phy_ptr) {
    logger.error("PHY not configured");
    return SRSRAN_ERROR;
  }
  
  state = RRC_MBS_STATE_CELL_SEARCH;
  
  // Configure PHY for cell search
  phy_interface_rrc::phy_cfg_t phy_cfg = {};
  phy_cfg.dl_arfcn = cfg_.dl_arfcn;
  
  if (phy_ptr->set_config(phy_cfg) != SRSRAN_SUCCESS) {
    logger.error("Failed to configure PHY for cell search");
    return SRSRAN_ERROR;
  }
  
  // Start cell search procedure
  phy_ptr->cell_search_start();
  
  logger.info("Cell search started");
  return SRSRAN_SUCCESS;
}

void rrc_mbs::cell_search_completed(const phy_interface_rrc_nr::cell_search_result_t& result)
{
  if (result.found) {
    logger.info("Cell found: PCI=%d, ARFCN=%d, RSRP=%.1f dBm", 
                result.pci, result.arfcn, result.rsrp_dbm);
    
    current_cell.pci = result.pci;
    current_cell.arfcn = result.arfcn;
    current_cell.rsrp_dbm = result.rsrp_dbm;
    
    // Start camping on cell
    state = RRC_MBS_STATE_CELL_SELECT;
    cell_select();
  } else {
    logger.warning("Cell search failed");
    state = RRC_MBS_STATE_IDLE;
    
    // Retry cell search after delay
    if (task_sched_ptr) {
      task_sched_ptr->defer_task(5000, [this]() { cell_search(); });
    }
  }
}

int rrc_mbs::cell_select()
{
  logger.info("Selecting cell PCI=%d", current_cell.pci);
  
  if (!phy_ptr) {
    logger.error("PHY not configured");
    return SRSRAN_ERROR;
  }
  
  // Configure PHY for the selected cell
  phy_interface_rrc::cell_cfg_t cell_cfg = {};
  cell_cfg.pci = current_cell.pci;
  cell_cfg.dl_arfcn = current_cell.arfcn;
  
  if (phy_ptr->set_cell_config(cell_cfg) != SRSRAN_SUCCESS) {
    logger.error("Failed to configure cell");
    return SRSRAN_ERROR;
  }
  
  state = RRC_MBS_STATE_CONNECTED;
  serving_cell_configured = true;
  
  logger.info("Cell selected successfully");
  
  // Start reading system information
  read_system_information();
  
  return SRSRAN_SUCCESS;
}

void rrc_mbs::read_system_information()
{
  logger.info("Reading system information");
  
  // Request MIB and SIBs from PHY
  if (phy_ptr) {
    phy_ptr->read_system_information();
  }
}

void rrc_mbs::handle_sib1(const asn1::rrc_nr::sib1_s& sib1)
{
  logger.info("Received SIB1");
  
  // Process SIB1 for MBS configuration
  if (sib1.si_sched_info_present) {
    for (const auto& si_msg : sib1.si_sched_info.sched_info_list) {
      for (const auto& sib_type : si_msg.sib_map_info) {
        if (sib_type.type == asn1::rrc_nr::sib_type_info_s::type_e_::sib13_v1610) {
          logger.info("SIB13 (MBS) is scheduled");
          // Request SIB13 for MBS configuration
          request_sib13();
        }
      }
    }
  }
}

void rrc_mbs::handle_sib13(const uint8_t* payload, uint32_t nof_bytes)
{
  logger.info("Received SIB13 (MBS configuration)");
  
  // Parse SIB13 for MBS session information
  asn1::cbit_ref bref(payload, nof_bytes);
  asn1::rrc_nr::sib13_r16_s sib13;
  
  if (sib13.unpack(bref) != asn1::SRSASN_SUCCESS) {
    logger.error("Failed to unpack SIB13");
    return;
  }
  
  // Process MBS common configuration
  if (sib13.mbs_common_cfg_r16_present) {
    process_mbs_common_config(sib13.mbs_common_cfg_r16);
  }
  
  // Process MBS session list
  if (sib13.mbs_session_info_list_r16_present) {
    for (const auto& session_info : sib13.mbs_session_info_list_r16) {
      process_mbs_session_info(session_info);
    }
  }
  
  mbs_sessions_configured = true;
  logger.info("MBS sessions configured from SIB13");
}

void rrc_mbs::process_mbs_common_config(const asn1::rrc_nr::mbs_common_cfg_r16_s& common_cfg)
{
  logger.info("Processing MBS common configuration");
  
  // Configure MBS frequency information
  if (common_cfg.mbs_freq_info_list_r16_present) {
    for (const auto& freq_info : common_cfg.mbs_freq_info_list_r16) {
      logger.info("MBS frequency: %d", freq_info.carrier_freq_r16);
    }
  }
  
  // Configure MBS neighboring cell information
  if (common_cfg.mbs_neighbor_cell_list_r16_present) {
    for (const auto& neighbor : common_cfg.mbs_neighbor_cell_list_r16) {
      logger.info("MBS neighbor cell: PCI=%d", neighbor.pci_r16);
    }
  }
}

void rrc_mbs::process_mbs_session_info(const asn1::rrc_nr::mbs_session_info_r16_s& session_info)
{
  uint32_t session_id = session_info.mbs_session_id_r16.to_number();
  
  logger.info("Processing MBS session: ID=%d", session_id);
  
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  // Create or update MBS session
  mbs_session_t& session = mbs_sessions[session_id];
  session.session_id = session_id;
  session.active = false;
  
  // Process session configuration
  if (session_info.mbs_session_cfg_r16_present) {
    const auto& session_cfg = session_info.mbs_session_cfg_r16;
    
    // Configure MBS service area
    if (session_cfg.mbs_service_area_cfg_r16_present) {
      logger.info("MBS service area configured for session %d", session_id);
    }
    
    // Configure MBS session scheduling
    if (session_cfg.mbs_session_sched_cfg_r16_present) {
      logger.info("MBS session scheduling configured for session %d", session_id);
    }
  }
  
  // Check if this session matches our target service
  if (session_id == cfg_.target_service_id) {
    logger.info("Found target MBS session: %d", session_id);
    session.active = true;
    configure_mbs_session(session_id);
  }
}

int rrc_mbs::configure_mbs_session(uint32_t session_id)
{
  logger.info("Configuring MBS session: %d", session_id);
  
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  auto it = mbs_sessions.find(session_id);
  if (it == mbs_sessions.end()) {
    logger.error("MBS session %d not found", session_id);
    return SRSRAN_ERROR;
  }
  
  mbs_session_t& session = it->second;
  
  // Configure MAC for MBS session
  if (mac_ptr) {
    mac_interface_rrc::mbs_cfg_t mbs_cfg = {};
    mbs_cfg.session_id = session_id;
    mbs_cfg.enable = true;
    
    if (mac_ptr->set_mbs_config(mbs_cfg) != SRSRAN_SUCCESS) {
      logger.error("Failed to configure MAC for MBS session %d", session_id);
      return SRSRAN_ERROR;
    }
  }
  
  // Configure PDCP for MBS session
  if (pdcp_ptr) {
    pdcp_interface_rrc::mbs_cfg_t pdcp_cfg = {};
    pdcp_cfg.session_id = session_id;
    pdcp_cfg.enable = true;
    
    if (pdcp_ptr->set_mbs_config(pdcp_cfg) != SRSRAN_SUCCESS) {
      logger.error("Failed to configure PDCP for MBS session %d", session_id);
      return SRSRAN_ERROR;
    }
  }
  
  session.configured = true;
  logger.info("MBS session %d configured successfully", session_id);
  
  return SRSRAN_SUCCESS;
}

void rrc_mbs::request_sib13()
{
  logger.info("Requesting SIB13");
  
  if (phy_ptr) {
    phy_ptr->request_system_information(13);
  }
}

void rrc_mbs::process_mbs_messages()
{
  // Process any pending MBS messages from lower layers
  // This would handle MCCH updates, session start/stop notifications, etc.
}

void rrc_mbs::update_mbs_sessions()
{
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  // Update status of active MBS sessions
  for (auto& session : mbs_sessions) {
    if (session.second.active && session.second.configured) {
      // Check session health, update metrics, etc.
    }
  }
}

bool rrc_mbs::is_mbs_session_active(uint32_t session_id) const
{
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  auto it = mbs_sessions.find(session_id);
  if (it != mbs_sessions.end()) {
    return it->second.active && it->second.configured;
  }
  
  return false;
}

std::vector<uint32_t> rrc_mbs::get_active_mbs_sessions() const
{
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  std::vector<uint32_t> active_sessions;
  for (const auto& session : mbs_sessions) {
    if (session.second.active && session.second.configured) {
      active_sessions.push_back(session.first);
    }
  }
  
  return active_sessions;
}

} // namespace srsue_mbs
