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

#include "../../hdr/stack/mac_mbs/mac_mbs.h"
#include "srsran/common/standard_streams.h"
#include "srsran/mac/mac_sch_pdu_nr.h"

namespace srsue_mbs {

mac_mbs::mac_mbs(srslog::basic_logger& logger) :
  logger(logger),
  phy_ptr(nullptr),
  rlc_ptr(nullptr),
  pdcp_ptr(nullptr),
  task_sched_ptr(nullptr),
  mbs_configured(false),
  g_rnti(0),
  tti_counter(0)
{
  // Initialize MBS sessions
  mbs_sessions.clear();
  
  // Initialize metrics
  reset_metrics();
}

mac_mbs::~mac_mbs()
{
  stop();
}

int mac_mbs::init(const mac_mbs_cfg_t& cfg,
                  phy_interface_mac_nr* phy,
                  rlc_interface_mac* rlc,
                  pdcp_interface_mac* pdcp,
                  srsran::task_sched_handle* task_sched)
{
  cfg_ = cfg;
  phy_ptr = phy;
  rlc_ptr = rlc;
  pdcp_ptr = pdcp;
  task_sched_ptr = task_sched;
  
  // Initialize MBS sessions
  for (const auto& session_cfg : cfg.mbs_sessions) {
    mbs_session_t session = {};
    session.session_id = session_cfg.session_id;
    session.lcid = session_cfg.lcid;
    session.active = false;
    session.configured = false;
    
    mbs_sessions[session.session_id] = session;
    logger.info("Added MBS session %d with LCID %d", session.session_id, session.lcid);
  }
  
  logger.info("MAC MBS initialized with %d sessions", mbs_sessions.size());
  return SRSRAN_SUCCESS;
}

void mac_mbs::stop()
{
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  // Stop all MBS sessions
  for (auto& session : mbs_sessions) {
    session.second.active = false;
    session.second.configured = false;
  }
  
  mbs_configured = false;
  logger.info("MAC MBS stopped");
}

void mac_mbs::run_tti(uint32_t tti)
{
  tti_counter = tti;
  
  // Process MBS downlink data
  process_mbs_downlink();
  
  // Update MBS metrics
  update_metrics();
}

int mac_mbs::set_mbs_config(const mac_interface_rrc::mbs_cfg_t& cfg)
{
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  logger.info("Configuring MBS session %d (enable=%s)", cfg.session_id, cfg.enable ? "true" : "false");
  
  auto it = mbs_sessions.find(cfg.session_id);
  if (it == mbs_sessions.end()) {
    logger.error("MBS session %d not found", cfg.session_id);
    return SRSRAN_ERROR;
  }
  
  mbs_session_t& session = it->second;
  session.active = cfg.enable;
  session.configured = cfg.enable;
  
  if (cfg.enable) {
    // Configure G-RNTI for this session
    g_rnti = 0xFFF4 + cfg.session_id; // G-RNTI range for MBS
    
    // Configure PHY for MBS reception
    if (phy_ptr) {
      phy_interface_mac_nr::mbs_cfg_t phy_cfg = {};
      phy_cfg.session_id = cfg.session_id;
      phy_cfg.g_rnti = g_rnti;
      phy_cfg.enable = true;
      
      if (phy_ptr->set_mbs_config(phy_cfg) != SRSRAN_SUCCESS) {
        logger.error("Failed to configure PHY for MBS session %d", cfg.session_id);
        return SRSRAN_ERROR;
      }
    }
    
    logger.info("MBS session %d enabled with G-RNTI 0x%04x", cfg.session_id, g_rnti);
  } else {
    // Disable MBS session
    if (phy_ptr) {
      phy_interface_mac_nr::mbs_cfg_t phy_cfg = {};
      phy_cfg.session_id = cfg.session_id;
      phy_cfg.enable = false;
      
      phy_ptr->set_mbs_config(phy_cfg);
    }
    
    logger.info("MBS session %d disabled", cfg.session_id);
  }
  
  mbs_configured = true;
  return SRSRAN_SUCCESS;
}

void mac_mbs::mbs_tb_decoded(uint32_t session_id, uint8_t* payload, uint32_t nof_bytes)
{
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  auto it = mbs_sessions.find(session_id);
  if (it == mbs_sessions.end() || !it->second.active) {
    logger.debug("Received MBS TB for inactive session %d", session_id);
    return;
  }
  
  mbs_session_t& session = it->second;
  
  logger.debug("Received MBS TB: session_id=%d, size=%d bytes", session_id, nof_bytes);
  
  // Update session metrics
  session.rx_bytes += nof_bytes;
  session.rx_pdus++;
  
  // Parse MAC PDU
  srsran::mac_sch_pdu_nr pdu;
  if (pdu.unpack(payload, nof_bytes) != SRSRAN_SUCCESS) {
    logger.error("Failed to unpack MBS MAC PDU");
    session.rx_errors++;
    return;
  }
  
  // Process MAC subheaders and SDUs
  for (uint32_t i = 0; i < pdu.get_num_subpdus(); i++) {
    const auto& subpdu = pdu.get_subpdu(i);
    
    if (subpdu.is_sdu()) {
      uint32_t lcid = subpdu.get_lcid();
      
      // Check if this LCID belongs to our MBS session
      if (lcid == session.lcid) {
        // Forward SDU to upper layers
        forward_mbs_sdu(session_id, lcid, subpdu.get_sdu(), subpdu.get_sdu_length());
      } else {
        logger.debug("Received SDU for unknown LCID %d", lcid);
      }
    } else {
      // Process MAC CE
      process_mbs_mac_ce(session_id, subpdu);
    }
  }
}

void mac_mbs::forward_mbs_sdu(uint32_t session_id, uint32_t lcid, uint8_t* sdu, uint32_t nof_bytes)
{
  logger.debug("Forwarding MBS SDU: session_id=%d, lcid=%d, size=%d", session_id, lcid, nof_bytes);
  
  // Forward to RLC
  if (rlc_ptr) {
    rlc_ptr->write_pdu(lcid, sdu, nof_bytes);
  }
  
  // Update metrics
  auto it = mbs_sessions.find(session_id);
  if (it != mbs_sessions.end()) {
    it->second.rx_sdu_bytes += nof_bytes;
    it->second.rx_sdus++;
  }
}

void mac_mbs::process_mbs_mac_ce(uint32_t session_id, const srsran::mac_sch_subpdu_nr& subpdu)
{
  uint32_t lcid = subpdu.get_lcid();
  
  logger.debug("Processing MBS MAC CE: session_id=%d, lcid=%d", session_id, lcid);
  
  switch (lcid) {
    case 0x3A: // MBS session start CE
      handle_mbs_session_start_ce(session_id, subpdu.get_sdu(), subpdu.get_sdu_length());
      break;
    case 0x3B: // MBS session stop CE  
      handle_mbs_session_stop_ce(session_id, subpdu.get_sdu(), subpdu.get_sdu_length());
      break;
    default:
      logger.debug("Unknown MBS MAC CE: lcid=%d", lcid);
      break;
  }
}

void mac_mbs::handle_mbs_session_start_ce(uint32_t session_id, uint8_t* payload, uint32_t nof_bytes)
{
  logger.info("Received MBS session start CE for session %d", session_id);
  
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  auto it = mbs_sessions.find(session_id);
  if (it != mbs_sessions.end()) {
    it->second.session_active = true;
    logger.info("MBS session %d started", session_id);
  }
}

void mac_mbs::handle_mbs_session_stop_ce(uint32_t session_id, uint8_t* payload, uint32_t nof_bytes)
{
  logger.info("Received MBS session stop CE for session %d", session_id);
  
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  auto it = mbs_sessions.find(session_id);
  if (it != mbs_sessions.end()) {
    it->second.session_active = false;
    logger.info("MBS session %d stopped", session_id);
  }
}

void mac_mbs::process_mbs_downlink()
{
  // Check for pending MBS data from PHY
  if (!phy_ptr || !mbs_configured) {
    return;
  }
  
  // This would typically be called by PHY when MBS data is available
  // PHY would call mbs_tb_decoded() when transport blocks are successfully decoded
}

mac_mbs::mac_mbs_metrics_t mac_mbs::get_metrics()
{
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  mac_mbs_metrics_t metrics = {};
  
  for (const auto& session : mbs_sessions) {
    if (session.second.active) {
      metrics.nof_active_sessions++;
      metrics.total_rx_bytes += session.second.rx_bytes;
      metrics.total_rx_pdus += session.second.rx_pdus;
      metrics.total_rx_errors += session.second.rx_errors;
      metrics.total_rx_sdus += session.second.rx_sdus;
      metrics.total_rx_sdu_bytes += session.second.rx_sdu_bytes;
    }
  }
  
  metrics.tti = tti_counter;
  
  return metrics;
}

void mac_mbs::reset_metrics()
{
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  for (auto& session : mbs_sessions) {
    session.second.rx_bytes = 0;
    session.second.rx_pdus = 0;
    session.second.rx_errors = 0;
    session.second.rx_sdus = 0;
    session.second.rx_sdu_bytes = 0;
  }
}

void mac_mbs::update_metrics()
{
  // Update metrics periodically
  if (tti_counter % 1000 == 0) { // Every 1000 TTIs (1 second at 1ms TTI)
    auto metrics = get_metrics();
    
    if (metrics.nof_active_sessions > 0) {
      logger.info("MBS Metrics: active_sessions=%d, rx_bytes=%d, rx_pdus=%d, rx_errors=%d",
                  metrics.nof_active_sessions, metrics.total_rx_bytes, 
                  metrics.total_rx_pdus, metrics.total_rx_errors);
    }
  }
}

bool mac_mbs::is_mbs_session_active(uint32_t session_id) const
{
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  auto it = mbs_sessions.find(session_id);
  if (it != mbs_sessions.end()) {
    return it->second.active && it->second.session_active;
  }
  
  return false;
}

std::vector<uint32_t> mac_mbs::get_active_mbs_sessions() const
{
  std::lock_guard<std::mutex> lock(mbs_mutex);
  
  std::vector<uint32_t> active_sessions;
  for (const auto& session : mbs_sessions) {
    if (session.second.active && session.second.session_active) {
      active_sessions.push_back(session.first);
    }
  }
  
  return active_sessions;
}

} // namespace srsue_mbs
