
```
# 删除代码中的.gitee和__pycache__和.git的文件和目录
find . -type d \( -name ".gitee" -o -name "__pycache__" -o -name ".git" \) -exec rm -rf {} +

# 代码同步的命令
repo sync -c

# 生成补丁的命令
diff -ruN /root/OpenHarmony/cixin_myself/5.0.1/build /root/OpenHarmony/cixin/build > /root/OpenHarmony/cixin/z_cix_p1/cix_patch/001_build.patch
```