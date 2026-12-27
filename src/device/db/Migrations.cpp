#include "Migrations.h"

namespace db {

const Migration kMigrations[] = {
    {1, "0001_initial", R"sql(
CREATE TABLE IF NOT EXISTS tbl_meta (met_name TEXT PRIMARY KEY, met_value TEXT, met_updated_at INTEGER);
CREATE TABLE IF NOT EXISTS tbl_migration (mig_id TEXT PRIMARY KEY, mig_applied_at INTEGER, mig_app_version TEXT, mig_note TEXT);
CREATE TABLE IF NOT EXISTS tbl_gui_option (opt_id INTEGER PRIMARY KEY, opt_name TEXT, opt_text_value TEXT, opt_json_value TEXT);
CREATE UNIQUE INDEX IF NOT EXISTS ux_gui_option_by_name ON tbl_gui_option (opt_name);
CREATE TABLE IF NOT EXISTS tbl_gui_secret (sct_id INTEGER PRIMARY KEY, sct_name TEXT, sct_text_value TEXT, sct_json_value TEXT);
CREATE UNIQUE INDEX IF NOT EXISTS ux_gui_secret_by_name ON tbl_gui_secret (sct_name);
CREATE TABLE IF NOT EXISTS tbl_prop (prp_scope TEXT, prp_owner TEXT, prp_name TEXT, prp_value TEXT, PRIMARY KEY (prp_scope, prp_owner, prp_name));
CREATE TABLE IF NOT EXISTS tbl_job_item (job_name TEXT, job_key TEXT, job_state TEXT, job_done_at INTEGER, PRIMARY KEY (job_name, job_key)) WITHOUT ROWID;
)sql"},
    {2, "0002_game_list", R"sql(
CREATE TABLE IF NOT EXISTS tbl_root (rot_id INTEGER PRIMARY KEY, rot_path TEXT, rot_probe TEXT);
CREATE TABLE IF NOT EXISTS tbl_system (sys_key TEXT PRIMARY KEY, sys_name TEXT, sys_group TEXT, sys_core TEXT, sys_disc_based INTEGER, sys_count INTEGER, sys_rot_id INTEGER, sys_dir TEXT, sys_sort INTEGER);
CREATE TABLE IF NOT EXISTS tbl_group (grp_id INTEGER PRIMARY KEY, grp_catalogue TEXT, grp_name TEXT, grp_count INTEGER, grp_key TEXT);
CREATE TABLE IF NOT EXISTS tbl_game_file (gfl_id INTEGER PRIMARY KEY, gfl_list TEXT, gfl_sort INTEGER, gfl_rot_id INTEGER, gfl_path TEXT);
CREATE INDEX IF NOT EXISTS ix_game_file_by_list_sort ON tbl_game_file (gfl_list, gfl_sort);
)sql"},
    {3, "0003_lists", R"sql(
CREATE TABLE IF NOT EXISTS tbl_list (lst_id TEXT PRIMARY KEY, lst_kind TEXT, lst_name TEXT, lst_icon TEXT);
CREATE TABLE IF NOT EXISTS tbl_list_entry (lse_id INTEGER PRIMARY KEY, lse_lst_id TEXT, lse_sys_key TEXT, lse_path TEXT, lse_name TEXT);
CREATE INDEX IF NOT EXISTS ix_list_entry_by_lst_id ON tbl_list_entry (lse_lst_id);
)sql"},
};
const int kMigrationCount = int(sizeof(kMigrations) / sizeof(kMigrations[0]));

}  // namespace db
