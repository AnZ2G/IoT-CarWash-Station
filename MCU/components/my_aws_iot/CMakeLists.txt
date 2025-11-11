idf_component_register(
    SRCS "my_aws_iot.c"
    INCLUDE_DIRS "./"
    PRIV_REQUIRES 
        mqtt 
        json 
        log 
        freertos
        esp_timer
        esp_event
)

# 输出调试信息
message(STATUS "Component lib: ${COMPONENT_LIB}")
message(STATUS "Component dir: ${COMPONENT_DIR}")

# 检查文件是否存在
if(EXISTS "${COMPONENT_DIR}/certs/AmazonRootCA1.pem")
    message(STATUS "Found AmazonRootCA1.pem")
    target_add_binary_data(${COMPONENT_LIB} "certs/AmazonRootCA1.pem" TEXT)
else()
    message(FATAL_ERROR "AmazonRootCA1.pem not found in ${COMPONENT_DIR}/certs/")
endif()

if(EXISTS "${COMPONENT_DIR}/certs/certificate.pem.crt")
    message(STATUS "Found certificate.pem.crt")
    target_add_binary_data(${COMPONENT_LIB} "certs/certificate.pem.crt" TEXT)
else()
    message(FATAL_ERROR "certificate.pem.crt not found in ${COMPONENT_DIR}/certs/")
endif()

if(EXISTS "${COMPONENT_DIR}/certs/private.pem.key")
    message(STATUS "Found private.pem.key")
    target_add_binary_data(${COMPONENT_LIB} "certs/private.pem.key" TEXT)
else()
    message(FATAL_ERROR "private.pem.key not found in ${COMPONENT_DIR}/certs/")
endif()