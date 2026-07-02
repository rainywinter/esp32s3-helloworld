# 本文件是对AI行为的约束

- 新打开终端执行idf.py脚本时，必须且只能执行一次source "/Users/yc/.espressif/tools/activate_idf_v6.0.1.sh"命令，用于激活idf环境，在已有终端时无需重复执行
- 尽量复用终端，避免打开多个终端窗口
- 执行单次需求时，避免顺便修改优化不相关代码
- 不要修改sdkconfig
- 修改配置时，需要在sdkconfig.defaults中修改