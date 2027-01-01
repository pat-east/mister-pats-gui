#include "Migrations.h"

// The model of docs/CURATION.md, 3.4 (column comments are there). Nothing with a database is released, so the schema is changed here
// directly and the revision raised; a file of an older revision is set aside, not migrated (owner, 2026-12-28). From the first release
// with the database on, a change is a further step and steps only add.

namespace db {

const Migration kMigrations[] = {
    {7, "0007_registry", R"sql(
CREATE TABLE IF NOT EXISTS tbl_meta (met_name TEXT PRIMARY KEY, met_value TEXT, met_updated_at INTEGER);
CREATE TABLE IF NOT EXISTS tbl_migration (mig_id TEXT PRIMARY KEY, mig_applied_at INTEGER, mig_app_version TEXT, mig_note TEXT);
CREATE TABLE IF NOT EXISTS tbl_gui_option (opt_id INTEGER PRIMARY KEY, opt_name TEXT, opt_text_value TEXT, opt_json_value TEXT);
CREATE UNIQUE INDEX IF NOT EXISTS ux_gui_option_by_name ON tbl_gui_option (opt_name);
CREATE TABLE IF NOT EXISTS tbl_gui_secret (sct_id INTEGER PRIMARY KEY, sct_name TEXT, sct_text_value TEXT, sct_json_value TEXT);
CREATE UNIQUE INDEX IF NOT EXISTS ux_gui_secret_by_name ON tbl_gui_secret (sct_name);
CREATE TABLE IF NOT EXISTS tbl_prop (prp_scope TEXT, prp_owner TEXT, prp_name TEXT, prp_value TEXT, PRIMARY KEY (prp_scope, prp_owner, prp_name));
CREATE TABLE IF NOT EXISTS tbl_job_item (job_name TEXT, job_key TEXT, job_state TEXT, job_done_at INTEGER, PRIMARY KEY (job_name, job_key)) WITHOUT ROWID;
-- arcade groups (by manufacturer, by category): plain file lists, not part of the model yet
CREATE TABLE IF NOT EXISTS tbl_group (grp_id INTEGER PRIMARY KEY, grp_catalogue TEXT, grp_name TEXT, grp_count INTEGER, grp_key TEXT);
CREATE TABLE IF NOT EXISTS tbl_group_file (gpf_id INTEGER PRIMARY KEY, gpf_grp_key TEXT, gpf_sort INTEGER, gpf_rot_id TEXT, gpf_path TEXT);
CREATE INDEX IF NOT EXISTS ix_group_file_by_grp_key_sort ON tbl_group_file (gpf_grp_key, gpf_sort);
CREATE TABLE IF NOT EXISTS tbl_root (rot_id TEXT PRIMARY KEY, rot_probe TEXT);
CREATE TABLE IF NOT EXISTS tbl_system (sys_key TEXT PRIMARY KEY, sys_name TEXT, sys_group TEXT);
CREATE TABLE IF NOT EXISTS tbl_work (wrk_id TEXT PRIMARY KEY, wrk_created_at INTEGER);
CREATE TABLE IF NOT EXISTS tbl_game (gam_id TEXT PRIMARY KEY, gam_sys_key TEXT, gam_wrk_id TEXT, gam_media_key TEXT, gam_created_at INTEGER);
CREATE TABLE IF NOT EXISTS tbl_game_title (gtt_gam_id TEXT, gtt_seq INTEGER, gtt_source TEXT, gtt_region TEXT, gtt_title TEXT, gtt_title_key TEXT, PRIMARY KEY (gtt_gam_id, gtt_seq));
CREATE TABLE IF NOT EXISTS tbl_game_file (gfl_id INTEGER PRIMARY KEY, gfl_gam_id TEXT, gfl_rot_id TEXT, gfl_path TEXT, gfl_sort INTEGER, gfl_region TEXT, gfl_release TEXT, gfl_revision INTEGER, gfl_size_bytes INTEGER, gfl_state TEXT);
CREATE TABLE IF NOT EXISTS tbl_file_hash (fhs_gfl_id INTEGER, fhs_algo TEXT, fhs_value TEXT, PRIMARY KEY (fhs_gfl_id, fhs_algo)) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS tbl_file_path_history (fph_id INTEGER PRIMARY KEY, fph_gfl_id INTEGER, fph_rot_id TEXT, fph_path TEXT, fph_until_at INTEGER);
CREATE TABLE IF NOT EXISTS tbl_game_candidate (gcd_id INTEGER PRIMARY KEY, gcd_gfl_id INTEGER, gcd_rot_id TEXT, gcd_path TEXT, gcd_reason TEXT, gcd_found_at INTEGER);
CREATE TABLE IF NOT EXISTS tbl_game_field (gfd_gam_id TEXT, gfd_field TEXT, gfd_value TEXT, PRIMARY KEY (gfd_gam_id, gfd_field));
CREATE TABLE IF NOT EXISTS tbl_game_ref (grf_gam_id TEXT, grf_source TEXT, grf_ref TEXT, PRIMARY KEY (grf_gam_id, grf_source));
CREATE TABLE IF NOT EXISTS tbl_game_media (gmd_gam_id TEXT, gmd_kind TEXT, gmd_seq INTEGER, gmd_source TEXT, gmd_region TEXT, gmd_source_url TEXT, gmd_path TEXT, gmd_chosen INTEGER, PRIMARY KEY (gmd_gam_id, gmd_kind, gmd_seq));
CREATE TABLE IF NOT EXISTS tbl_game_edit (ged_id INTEGER PRIMARY KEY, ged_gam_id TEXT, ged_field TEXT, ged_old_value TEXT, ged_new_value TEXT, ged_actor TEXT, ged_batch_id TEXT, ged_changed_at INTEGER);
CREATE TABLE IF NOT EXISTS tbl_source_part (spt_gam_id TEXT, spt_source TEXT, spt_status TEXT, spt_fetched_at INTEGER, spt_ref TEXT, PRIMARY KEY (spt_gam_id, spt_source));
CREATE TABLE IF NOT EXISTS tbl_source_field (sfl_gam_id TEXT, sfl_field TEXT, sfl_seq INTEGER, sfl_source TEXT, sfl_region TEXT, sfl_value TEXT, PRIMARY KEY (sfl_gam_id, sfl_field, sfl_seq));
CREATE TABLE IF NOT EXISTS tbl_source_priority (spr_kind TEXT, spr_source TEXT, spr_priority INTEGER, spr_enabled INTEGER, PRIMARY KEY (spr_kind, spr_source)) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS tbl_list (lst_id TEXT PRIMARY KEY, lst_kind TEXT, lst_name TEXT);
CREATE TABLE IF NOT EXISTS tbl_list_entry (lse_id INTEGER PRIMARY KEY, lse_lst_id TEXT, lse_gam_id TEXT, lse_sys_key TEXT, lse_rot_id TEXT, lse_path TEXT, lse_name TEXT);
CREATE INDEX IF NOT EXISTS ix_game_by_sys_key ON tbl_game (gam_sys_key);
CREATE INDEX IF NOT EXISTS ix_game_file_by_rot_id_path ON tbl_game_file (gfl_rot_id, gfl_path);
CREATE INDEX IF NOT EXISTS ix_game_file_by_gam_id ON tbl_game_file (gfl_gam_id);
CREATE INDEX IF NOT EXISTS ix_list_entry_by_lst_id ON tbl_list_entry (lse_lst_id);
)sql"},
    {8, "0008_rom_ids", R"sql(
CREATE INDEX IF NOT EXISTS ix_file_hash_by_algo_value ON tbl_file_hash (fhs_algo, fhs_value);
)sql"},
    // Loose files over 4 MB have a sampled ROM id since here (RomId.h). No table changes: an older database is taken in again.
    {9, "0009_sampled_ids", R"sql(
DELETE FROM tbl_file_hash WHERE fhs_algo = 'rom';
)sql"},
    // A fresh import: no table changes; a database of revision 9 is set aside and the wizard reads the files again (owner, 2026-12-30).
    {10, "0010_fresh_import", R"sql(
)sql"},
    // Another fresh import for the owner's own test of the wizard: no table changes (owner, 2026-12-30).
    {11, "0011_fresh_import", R"sql(
)sql"},
    // The last fresh import before 0.11.0: no table changes; the wizard reads the files again (owner, 2027-01-01). From the release on, steps only add.
    {12, "0012_fresh_import", R"sql(
)sql"},
};

const int kMigrationCount = int(sizeof(kMigrations) / sizeof(kMigrations[0]));
const int kOldestSchemaVersion = 12;

}  // namespace db
