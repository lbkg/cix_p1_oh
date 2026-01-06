mount -o remount,rw /
rm -rf /usr/share
mkdir -p /usr/share
export LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/system/lib64/lib
cp -r vendor/etc/vulkan_file/vulkan /usr/share