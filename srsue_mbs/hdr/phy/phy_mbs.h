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

#ifndef SRSUE_MBS_PHY_MBS_H
#define SRSUE_MBS_PHY_MBS_H

#include "srsran/interfaces/radio_interfaces.h"
#include "srsran/interfaces/ue_interfaces.h"
#include "srsran/phy/phch/pdsch_nr.h"
#include "srsran/phy/phch/pdcch_nr.h"
#include "srsran/phy/sync/ssb.h"
#include "srsran/phy/ue/ue_cellsearch_nr.h"
#include "srsran/phy/ue/ue_dl_nr.h"
#include "srsran/common/logger.h"
#include "srsran/common/buffer_pool.h"

namespace srsue_mbs {

/**
 * @brief PHY MBS Arguments
 */
struct phy_mbs_args_t {
  // General PHY parameters
  uint32_t                 nof_phy_threads;
  std::string              equalizer_mode;
  float                    snr_ema_coeff;
  std::string              snr_estim_alg;
  
  // NR specific parameters
  uint32_t                 max_nof_prb;
  srsran_subcarrier_spacing_t scs;        // Subcarrier spacing
  srsran_cyclic_prefix_t   cp;            // Cyclic prefix
  
  // MBS specific parameters
  uint32_t                 mbs_rnti;      // MBS-RNTI
  uint32_t                 g_rnti;        // G-RNTI for multicast
  bool                     mbs_sib_decode_enable;
  bool                     mbs_mcch_decode_enable;
  
  // RF parameters
  double                   dl_freq_hz;
  double                   ul_freq_hz;
  uint32_t                 nof_rx_antennas;
  uint32_t                 nof_tx_antennas;
};

/**
 * @brief MBS Channel State Information
 */
struct mbs_csi_t {
  float                    rsrp_dbm;      // Reference Signal Received Power
  float                    rsrq_db;       // Reference Signal Received Quality
  float                    sinr_db;       // Signal to Interference plus Noise Ratio
  uint32_t                 cqi;           // Channel Quality Indicator
  uint32_t                 ri;            // Rank Indicator
  uint32_t                 pmi;           // Precoding Matrix Indicator
};

/**
 * @brief MBS PHY Metrics
 */
struct mbs_phy_metrics_t {
  // Signal quality
  mbs_csi_t                csi;
  
  // Decoding statistics
  uint32_t                 nof_mbs_pdsch_rx;
  uint32_t                 nof_mbs_pdsch_ok;
  uint32_t                 nof_mbs_pdcch_rx;
  uint32_t                 nof_mbs_pdcch_ok;
  
  // Error rates
  float                    mbs_bler;      // Block Error Rate
  float                    mbs_fer;       // Frame Error Rate
  
  // Throughput
  uint32_t                 mbs_tbs_sum;   // Transport Block Size sum
  uint32_t                 mbs_nof_bits_rx;
};

/**
 * @brief PHY MBS Interface
 */
class phy_mbs_interface
{
public:
  virtual ~phy_mbs_interface() = default;
  
  // Configuration
  virtual int  set_mbs_config(uint32_t mbs_rnti, uint32_t g_rnti) = 0;
  virtual void reset_mbs_config() = 0;
  
  // Signal processing
  virtual void process_mbs_pdcch(uint32_t tti, srsran_dci_dl_nr_t* dci_dl) = 0;
  virtual void process_mbs_pdsch(uint32_t tti, srsran_pdsch_res_nr_t* pdsch_res) = 0;
  
  // Measurements
  virtual void get_mbs_csi(mbs_csi_t& csi) = 0;
  virtual void get_metrics(mbs_phy_metrics_t& m) = 0;
  
  // Control
  virtual void start_mbs_reception() = 0;
  virtual void stop_mbs_reception() = 0;
};

/**
 * @brief PHY MBS Implementation for 3GPP Release 17
 * 
 * Handles:
 * - MBS PDCCH monitoring with G-RNTI/MBS-RNTI
 * - PDSCH decoding for MBS data
 * - SIB13 and MCCH reception
 * - CSI measurements for MBS channels
 */
class phy_mbs : public phy_mbs_interface
{
public:
  phy_mbs();
  ~phy_mbs();
  
  // Initialization
  int  init(const phy_mbs_args_t& args_, srsran::radio_interface_phy* radio_);
  void stop();
  
  // phy_mbs_interface
  int  set_mbs_config(uint32_t mbs_rnti, uint32_t g_rnti) override;
  void reset_mbs_config() override;
  
  void process_mbs_pdcch(uint32_t tti, srsran_dci_dl_nr_t* dci_dl) override;
  void process_mbs_pdsch(uint32_t tti, srsran_pdsch_res_nr_t* pdsch_res) override;
  
  void get_mbs_csi(mbs_csi_t& csi) override;
  void get_metrics(mbs_phy_metrics_t& m) override;
  
  void start_mbs_reception() override;
  void stop_mbs_reception() override;
  
  // Main processing functions
  void run_tti(uint32_t tti);
  void process_dl_slot(uint32_t slot_idx);
  
  // Signal processing
  void decode_mbs_sib13(uint32_t tti);
  void decode_mbs_mcch(uint32_t tti);
  
private:
  // Logger
  srslog::basic_logger&             logger;
  
  // Configuration
  phy_mbs_cfg_t                     cfg_;
  bool                              initialized;
  bool                              cell_search_in_progress;
  bool                              serving_cell_configured;
  bool                              mbs_configured;
  
  // Radio and layer interfaces
  srsran::radio_interface_phy*      radio_ptr;
  mac_interface_phy_nr*             mac_ptr;
  rrc_interface_phy*                rrc_ptr;
  srsran::task_sched_handle*        task_sched_ptr;
  
  // NR PHY components
  srsran_ue_cellsearch_nr_t         cell_search;
  srsran_ue_dl_nr_t                 ue_dl;
  srsran_ue_pdcch_nr_t              ue_pdcch;
  srsran_ue_pdsch_nr_t              ue_pdsch;
  
  // Cell and MBS configuration
  struct {
    uint32_t pci;
    uint32_t arfcn;
    float    rsrp_dbm;
    uint32_t dl_bw;
    uint32_t ul_bw;
  } serving_cell;
  
  struct {
    uint32_t session_id;
    uint16_t g_rnti;
    bool     enable;
  } mbs_cfg;
  
  struct {
    uint32_t band;
    uint32_t arfcn;
  } cell_search_cfg;
  
  // Processing buffers
  cf_t*                             sf_buffer;
  srsran::byte_buffer_pool*         buffer_pool;
  
  // DCI tracking
  srsran_dci_dl_nr_t                last_dci_dl;
  bool                              dci_received;
  
  // Metrics and counters
  uint32_t                          tti_count;
  struct phy_mbs_metrics_t {
    uint32_t tti;
    uint32_t mbs_pdsch_decoded;
    uint32_t mbs_pdsch_errors;
    float    mbs_tb_size_avg;
    float    mbs_mcs_avg;
  } metrics;
  uint32_t                          mbs_rnti;
  uint32_t                          g_rnti;
  bool                              mbs_configured;
  
  // Signal processing buffers
  cf_t*                             rx_buffer[SRSRAN_MAX_PORTS];
  uint32_t                          buffer_len;
  
  // Channel estimation and CSI
  srsran_chest_dl_res_t             chest_res;
  mbs_csi_t                         current_csi;
  
  // Metrics
  mbs_phy_metrics_t                 metrics;
  std::mutex                        metrics_mutex;
  
  // Internal functions
  void init_nr_phy_components();
  void deinit_nr_phy_components();
  
  void update_csi_measurements(const srsran_chest_dl_res_t& chest_res);
  void update_metrics(bool pdcch_ok, bool pdsch_ok, uint32_t tbs);
  
  // PDCCH processing
  bool search_mbs_pdcch(uint32_t tti, srsran_dci_dl_nr_t* dci_dl);
  void monitor_mbs_rnti(uint32_t tti, srsran_dci_dl_nr_t* dci_dl);
  void monitor_g_rnti(uint32_t tti, srsran_dci_dl_nr_t* dci_dl);
  
  // PDSCH processing  
  bool decode_mbs_pdsch(uint32_t tti, const srsran_dci_dl_nr_t& dci_dl, 
                        srsran_pdsch_res_nr_t* pdsch_res);
  void handle_mbs_transport_block(uint8_t* payload, uint32_t nof_bytes, uint32_t tti);
};

} // namespace srsue_mbs

#endif // SRSUE_MBS_PHY_MBS_H
