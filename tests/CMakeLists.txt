# 协议编解码单元测试 (仅依赖 foc_link)
add_executable(test_protocol test_protocol.cpp)
target_link_libraries(test_protocol PRIVATE foc_link Qt6::Test)
add_test(NAME test_protocol COMMAND test_protocol)
set_tests_properties(test_protocol PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# 数据通路集成测试 (MotorLink + 仿真器, 需要 foc_core)
if(TARGET foc_core)
    add_executable(test_link_sim test_link_sim.cpp)
    target_link_libraries(test_link_sim PRIVATE foc_core Qt6::Test)
    add_test(NAME test_link_sim COMMAND test_link_sim)
    set_tests_properties(test_link_sim PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(test_step test_step.cpp)
    target_link_libraries(test_step PRIVATE foc_core Qt6::Test)
    add_test(NAME test_step COMMAND test_step)
    set_tests_properties(test_step PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
