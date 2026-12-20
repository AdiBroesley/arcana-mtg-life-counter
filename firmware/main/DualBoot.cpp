#include "DualBoot.hpp"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <cstring>

namespace mtg::dualboot {
void bootOnce() {
 const auto* factory=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_FACTORY,nullptr);
 esp_app_desc_t desc;
 if(!factory||esp_ota_get_partition_description(factory,&desc)!=ESP_OK||std::strcmp(desc.project_name,"lifetiles")!=0)return;
 const auto* running=esp_ota_get_running_partition();
 if(running&&nvs_flash_init()==ESP_OK) {
  nvs_handle_t handle;
  if(nvs_open("dualboot",NVS_READWRITE,&handle)==ESP_OK) {
   char label[17]={};size_t size=sizeof(label);
   if(nvs_get_str(handle,"arcana",label,&size)!=ESP_OK||std::strcmp(label,running->label)!=0){nvs_set_str(handle,"arcana",running->label);nvs_commit(handle);}
   nvs_close(handle);
  }
 }
 // Booting the factory app next time clears the OTA selection; the chooser sets it again.
 if(esp_ota_set_boot_partition(factory)!=ESP_OK)ESP_LOGE("dualboot","next boot stays in ARCANA");
}
}
