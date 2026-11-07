// Included inside the hardware service namespace; all calls stay on its task.
bool start_setup_server(){
 if(http_server)return true;
 httpd_config_t cfg=HTTPD_DEFAULT_CONFIG();cfg.stack_size=6144;cfg.max_uri_handlers=4;
 httpd_handle_t candidate=nullptr;
 if(httpd_start(&candidate,&cfg)!=ESP_OK)return false;
 http_server=candidate;
 httpd_uri_t page{};page.uri="/";page.method=HTTP_GET;page.handler=page_handler;
 httpd_uri_t state{};state.uri="/api/status";state.method=HTTP_GET;state.handler=status_handler;
 httpd_uri_t setup{};setup.uri="/api/setup";setup.method=HTTP_POST;setup.handler=setup_handler;
 if(httpd_register_uri_handler(http_server,&page)!=ESP_OK||httpd_register_uri_handler(http_server,&state)!=ESP_OK||httpd_register_uri_handler(http_server,&setup)!=ESP_OK){
  // Retain a handle when stop fails so cleanup can retry it, rather than
  // leaking a partially registered server behind a false UI state.
  if(httpd_stop(http_server)==ESP_OK)http_server=nullptr;
  return false;
 }
 return true;
}
bool cleanup_setup_radio(const NetworkConfig &cfg){
 bool clean=true;
 if(http_server){if(httpd_stop(http_server)==ESP_OK)http_server=nullptr;else clean=false;}
 if(cfg.ssid[0]){if(esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK)clean=false;}
 else if(wifi_started){if(esp_wifi_stop()==ESP_OK)wifi_started=false;else clean=false;}
 else if(esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK)clean=false;
 ap_active=false;ap_cleanup_pending=!clean;
 {Guard lock(status_mutex);status.provisioning=false;status.ip[0]=0;}
 return clean;
}
void toggle_ap(bool enabled){
 const auto cfg=net_config();
 if(!enabled){
  if(!ap_active&&!ap_cleanup_pending&&!http_server)return;
  const bool clean=cleanup_setup_radio(cfg);
  message(clean?"设置热点已关闭":"热点关闭待重试");return;
 }
 if(ap_active&&!ap_cleanup_pending)return;
 if(ap_cleanup_pending&&!cleanup_setup_radio(cfg)){message("热点清理待重试");return;}
 if(esp_wifi_set_mode(cfg.ssid[0]?WIFI_MODE_APSTA:WIFI_MODE_AP)!=ESP_OK){message("热点启动失败");return;}
 // Radio configuration and HTTP readiness are distinct. Every subsequent
 // failure rolls the radio back even though ap_active has not become true.
 ap_cleanup_pending=true;
 wifi_config_t ap{};
 memcpy(ap.ap.ssid,AP_SSID,sizeof(AP_SSID));memcpy(ap.ap.password,AP_PASSWORD,sizeof(AP_PASSWORD));
 ap.ap.ssid_len=strlen(AP_SSID);ap.ap.channel=1;ap.ap.max_connection=2;ap.ap.authmode=WIFI_AUTH_WPA2_PSK;
 if(esp_wifi_set_config(WIFI_IF_AP,&ap)!=ESP_OK){cleanup_setup_radio(cfg);message("热点配置失败");return;}
 if(!wifi_started){if(esp_wifi_start()!=ESP_OK){cleanup_setup_radio(cfg);message("热点启动失败");return;}wifi_started=true;}
 if(!start_setup_server()){cleanup_setup_radio(cfg);message("设置页面启动失败，稍后重试");return;}
 ap_active=true;ap_cleanup_pending=false;
 Guard lock(status_mutex);status.provisioning=true;
 snprintf(status.ip,sizeof(status.ip),"192.168.4.1");snprintf(status.message,sizeof(status.message),"连接 Juanjuan-Setup，密码 juanjuan");
}
