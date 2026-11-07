"""Compile the actual provisioning lifecycle with injected ESP-IDF failures.

This checks control flow and resource ownership, not physical Wi-Fi behaviour.
"""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCENARIOS = r'''
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
constexpr int ESP_OK=0,ESP_FAIL=-1,WIFI_MODE_STA=1,WIFI_MODE_AP=2,WIFI_MODE_APSTA=3,WIFI_IF_AP=1,WIFI_AUTH_WPA2_PSK=3,HTTP_GET=1,HTTP_POST=2;
constexpr char AP_SSID[]="test-ap",AP_PASSWORD[]="test-only";
struct NetworkConfig {char ssid[33]{};};NetworkConfig network;
struct wifi_config_t {struct {char ssid[33]{},password[65]{};int ssid_len=0,channel=0,max_connection=0,authmode=0;}ap;};
using httpd_handle_t=void *;
struct httpd_config_t {int stack_size=0,max_uri_handlers=0;};
#define HTTPD_DEFAULT_CONFIG() httpd_config_t{}
struct httpd_uri_t {const char *uri=nullptr;int method=0;int (*handler)(void *)=nullptr;};
int page_handler(void *){return 0;}int status_handler(void *){return 0;}int setup_handler(void *){return 0;}
struct Guard {explicit Guard(int){}};int status_mutex=0;
struct {bool provisioning=false;char ip[32]{},message[128]{};}status;
bool ap_active=false,ap_cleanup_pending=false,wifi_started=false,running=false;
httpd_handle_t http_server=nullptr;
int mode=WIFI_MODE_STA,fail_enter=0,fail_config=0,fail_start=0,fail_http=0,fail_handler=0,fail_restore=0,fail_stop=0,fail_http_stop=0;
int wifi_stops=0,http_starts=0,http_stops=0,handlers=0,live_servers=0;
NetworkConfig net_config(){return network;}void message(const char *text){std::snprintf(status.message,sizeof(status.message),"%s",text);}
bool failing(int &counter){if(counter){--counter;return true;}return false;}
int esp_wifi_set_mode(int next){if(next==WIFI_MODE_STA?failing(fail_restore):failing(fail_enter))return ESP_FAIL;mode=next;return ESP_OK;}
int esp_wifi_set_config(int,wifi_config_t *){return failing(fail_config)?ESP_FAIL:ESP_OK;}
int esp_wifi_start(){if(failing(fail_start))return ESP_FAIL;running=true;return ESP_OK;}
int esp_wifi_stop(){++wifi_stops;if(failing(fail_stop))return ESP_FAIL;running=false;return ESP_OK;}
int httpd_start(httpd_handle_t *out,httpd_config_t *){++http_starts;if(failing(fail_http))return ESP_FAIL;assert(live_servers==0);++live_servers;*out=reinterpret_cast<void *>(1);return ESP_OK;}
int httpd_register_uri_handler(httpd_handle_t server,httpd_uri_t *){assert(server);++handlers;return handlers==fail_handler?ESP_FAIL:ESP_OK;}
int httpd_stop(httpd_handle_t server){assert(server);++http_stops;if(failing(fail_http_stop))return ESP_FAIL;assert(live_servers==1);--live_servers;return ESP_OK;}
#include "chameleon_provisioning.inc"
void reset(bool saved=false,bool started=false){
 assert(live_servers==0);network={};if(saved)std::strcpy(network.ssid,"fixture");
 status={};ap_active=ap_cleanup_pending=false;wifi_started=running=started;http_server=nullptr;mode=WIFI_MODE_STA;
 fail_enter=fail_config=fail_start=fail_http=fail_handler=fail_restore=fail_stop=fail_http_stop=0;
 wifi_stops=http_starts=http_stops=handlers=live_servers=0;
}
void clean(bool saved){assert(!ap_active&&!ap_cleanup_pending&&!http_server&&!status.provisioning&&!status.ip[0]&&live_servers==0);if(saved)assert(mode==WIFI_MODE_STA&&running);else assert(!running);}
int main(){
 for(bool saved:{false,true}){
  reset(saved,saved);toggle_ap(true);assert(ap_active&&!ap_cleanup_pending&&running&&status.provisioning&&live_servers==1);
  toggle_ap(true);assert(http_starts==1);toggle_ap(false);clean(saved);const auto stops=wifi_stops;toggle_ap(false);assert(wifi_stops==stops);
  for(int cause=0;cause<4;++cause){
   reset(saved,saved);if(cause==0)fail_http=1;if(cause==1)fail_handler=2;if(cause==2)fail_config=1;if(cause==3){if(saved)continue;fail_start=1;}
   toggle_ap(true);clean(saved);toggle_ap(false);clean(saved);
   handlers=0;fail_handler=0;toggle_ap(true);assert(ap_active&&status.provisioning);toggle_ap(false);clean(saved);
  }
 }
 reset();fail_handler=1;fail_http_stop=2;toggle_ap(true);assert(ap_cleanup_pending&&!ap_active&&http_server&&live_servers==1&&!running);
 toggle_ap(false);clean(false);assert(http_stops==3);
 reset();fail_http=1;fail_stop=1;toggle_ap(true);assert(ap_cleanup_pending&&!ap_active&&running);
 toggle_ap(false);clean(false);assert(wifi_stops==2);
 reset(true,true);fail_http=1;fail_restore=1;toggle_ap(true);assert(ap_cleanup_pending&&!ap_active&&mode==WIFI_MODE_APSTA);
 toggle_ap(false);clean(true);
 reset(true,true);fail_enter=1;toggle_ap(true);assert(!ap_active&&mode==WIFI_MODE_STA&&running&&http_starts==0);
 std::puts("Provisioning lifecycle: happy paths, four startup failures, rollback failures, retry and duplicate requests passed.");
}
'''


class ProvisioningLifecycleTest(unittest.TestCase):
    def test_real_lifecycle_rolls_back_and_retries_failed_cleanup(self):
        compiler = shutil.which("c++") or shutil.which("clang++")
        if not compiler:
            self.skipTest("C++ compiler unavailable")
        with tempfile.TemporaryDirectory(prefix="chameleon-provisioning-") as directory:
            folder = Path(directory)
            source, executable = folder / "checks.cpp", folder / "checks"
            source.write_text(SCENARIOS)
            result = subprocess.run(
                [compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 "-fsanitize=undefined", "-fno-sanitize-recover=all",
                 "-I", str(ROOT / "main"), str(source), "-o", str(executable)],
                text=True, capture_output=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            result = subprocess.run([str(executable)], text=True, capture_output=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
