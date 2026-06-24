<template>
	<view class="content">
		<view class="text-area">
			<text class="title">{{ title }}</text>
		</view>
	</view>
	<button class="bluetooth-btn" @click="goToBluetooth">蓝牙设备</button>
</template>

<script setup lang="ts">
import { ref } from 'vue';
import { scanBluetoothDevices } from '@/utils/bluetooth';

const title = ref('Hello');

const goToBluetooth = async () => {
	console.log('[首页] 点击蓝牙设备按钮');

	// 先尝试读取保存的设备列表
	const savedDevices = uni.getStorageSync('bluetoothDevices');

	if (savedDevices && Array.isArray(savedDevices) && savedDevices.length > 0) {
		console.log('[首页] 发现保存的设备列表，直接跳转');
		uni.navigateTo({
			url: '/pages/bluetooth/bluetooth',
		});
		return;
	}

	// 没有保存的设备列表，进行扫描
	console.log('[首页] 没有保存的设备列表，开始扫描');
	uni.showLoading({ title: '扫描中...' });

	const result = await scanBluetoothDevices();
	uni.hideLoading();

	if (result.success) {
		uni.setStorageSync('bluetoothDevices', result.devices);
		uni.navigateTo({
			url: '/pages/bluetooth/bluetooth',
		});
	} else {
		const err = result.error;
		if (err?.errCode === 10001) {
			uni.showModal({
				title: '蓝牙未开启',
				content: `请在系统设置中开启蓝牙后重试\n错误码: ${err.errCode}\n错误信息: ${err.errMsg}`,
				showCancel: false,
			});
		} else {
			uni.showModal({
				title: '扫描失败',
				content: `错误码: ${err?.errCode}\n错误信息: ${err?.errMsg || '未知错误'}`,
				showCancel: false,
			});
		}
	}
};
</script>

<style>
.content {
	display: flex;
	flex-direction: column;
	align-items: center;
	justify-content: flex-start;
	padding-top: 100rpx;
	height: 100vh;
}

.text-area {
	display: flex;
	justify-content: center;
}

.title {
	font-size: 36rpx;
	color: #8f8f94;
}

.bluetooth-btn {
	position: fixed;
	top: 33.3vh;
	left: 50%;
	transform: translateX(-50%);
	padding: 20rpx 60rpx;
	font-size: 32rpx;
	background-color: #07c160;
	color: #fff;
	border-radius: 40rpx;
}
</style>
