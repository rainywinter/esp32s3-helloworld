<template>
	<view class="wifi-container">
		<view class="wifi-panel">
			<view class="panel-header">
				<view class="panel-title">📶 WiFi网络列表</view>
				<view class="panel-info">共 {{ total }} 个网络</view>
			</view>

			<scroll-view class="wifi-scroll" scroll-y>
				<view v-if="wifiList.length === 0" class="empty-wifi">
					<text>正在扫描WiFi网络...</text>
				</view>
				<view
					v-for="(wifi, index) in sortedWifiList"
					:key="index"
					class="wifi-item"
					:class="{
						selected: selectedSSID === wifi.ssid,
						connected: isConnectedTo(wifi.ssid),
					}"
					@click="handleSelect(wifi)"
				>
					<view class="wifi-icon">
						<text class="signal-icon">{{ getSignalIcon(wifi.rssi) }}</text>
					</view>
					<view class="wifi-info">
						<text class="wifi-name">{{ formatSSID(wifi.ssid) }}</text>
						<view class="wifi-status">
							<text class="wifi-rssi">信号: {{ wifi.rssi }}dBm</text>
							<text v-if="isConnectedTo(wifi.ssid)" class="connected-badge"
								>✓ 已连接</text
							>
						</view>
						<text
							v-if="isConnectedTo(wifi.ssid) && getConnectedIP()"
							class="ip-text"
							>IP: {{ getConnectedIP() }}</text
						>
					</view>
					<view class="wifi-select">
						<text v-if="selectedSSID === wifi.ssid" class="check-icon">✓</text>
					</view>
				</view>
				<!-- 占位空间，确保列表滚动到底部时操作栏不遮挡最后一项 -->
				<view class="scroll-placeholder" v-if="selectedSSID"></view>
			</scroll-view>
		</view>

		<!-- 固定在底部的操作栏 -->
		<view class="action-bar" v-if="selectedSSID">
			<view class="selected-info">
				<text>已选择: {{ selectedSSID }}</text>
			</view>
			<button class="connect-btn" @click="handleConnect">连接此网络</button>
		</view>
	</view>
</template>

<script setup lang="ts">
import { ref, computed } from 'vue';

export interface WiFiItem {
	ssid: string;
	rssi: number;
}

const props = defineProps<{
	wifiList: WiFiItem[];
	total: number;
	connectedSSID?: string;
	connectedIP?: string;
}>();

const emit = defineEmits<{
	select: [wifi: WiFiItem];
	connect: [ssid: string];
}>();

const selectedSSID = ref('');

// 使用 computed 确保响应式
const currentConnectedSSID = computed(() => props.connectedSSID || '');
const currentConnectedIP = computed(() => props.connectedIP || '');

// 排序后的WiFi列表：已连接的Wi-Fi置顶
const sortedWifiList = computed(() => {
	const connectedSSID = currentConnectedSSID.value;
	return [...props.wifiList].sort((a, b) => {
		const aConnected = a.ssid === connectedSSID;
		const bConnected = b.ssid === connectedSSID;
		if (aConnected && !bConnected) return -1;
		if (!aConnected && bConnected) return 1;
		return 0;
	});
});

// 判断指定SSID是否已连接
const isConnectedTo = (ssid: string): boolean => {
	return currentConnectedSSID.value === ssid;
};

// 获取已连接的IP地址
const getConnectedIP = (): string => {
	return currentConnectedIP.value;
};

const getSignalIcon = (rssi: number): string => {
	if (rssi >= -50) return '📶';
	if (rssi >= -60) return '📶';
	if (rssi >= -70) return '📡';
	if (rssi >= -80) return '📡';
	return '📶';
};

const formatSSID = (ssid: string): string => {
	if (!ssid || ssid.trim() === '') {
		return '(隐藏网络)';
	}
	return ssid;
};

const handleSelect = (wifi: WiFiItem) => {
	// 如果点击的是已选中的WiFi，则取消选中
	if (selectedSSID.value === wifi.ssid) {
		selectedSSID.value = '';
	} else {
		selectedSSID.value = wifi.ssid;
	}
	emit('select', wifi);
};

const handleConnect = () => {
	if (selectedSSID.value) {
		emit('connect', selectedSSID.value);
		selectedSSID.value = ''; // 点击后立即清空选中状态，隐藏操作栏
	}
};
</script>

<style lang="scss" scoped>
.wifi-container {
	position: relative;
	margin-top: 20rpx;
}

.wifi-panel {
	background-color: #fff;
	border-radius: 10rpx;
	border: 1rpx solid #eee;
	padding: 20rpx;
	display: flex;
	flex-direction: column;
	max-height: 800rpx;
}

.panel-header {
	display: flex;
	justify-content: space-between;
	align-items: center;
	margin-bottom: 20rpx;
	padding-bottom: 15rpx;
	border-bottom: 1rpx solid #f0f0f0;
}

.panel-title {
	font-size: 30rpx;
	font-weight: 600;
	color: #333;
}

.panel-info {
	font-size: 24rpx;
	color: #999;
}

.wifi-scroll {
	flex: 1;
	overflow-y: auto;
	min-height: 0;
}

.empty-wifi {
	display: flex;
	align-items: center;
	justify-content: center;
	height: 200rpx;
	color: #999;
	font-size: 28rpx;
}

.wifi-item {
	display: flex;
	align-items: center;
	padding: 20rpx 15rpx;
	border-radius: 10rpx;
	background-color: #f9f9f9;
	margin-bottom: 15rpx;
	cursor: pointer;
	transition: all 0.3s;

	&:active,
	&.selected {
		background-color: #e8f4fd;
		border: 1rpx solid #007aff;
	}

	&:last-child {
		margin-bottom: 0;
	}
}

.wifi-icon {
	width: 60rpx;
	height: 60rpx;
	display: flex;
	align-items: center;
	justify-content: center;
	font-size: 36rpx;
}

.wifi-info {
	flex: 1;
	margin-left: 15rpx;
}

.wifi-name {
	display: block;
	font-size: 28rpx;
	font-weight: 500;
	color: #333;
	margin-bottom: 5rpx;
}

.wifi-status {
	display: flex;
	align-items: center;
	gap: 10rpx;
}

.wifi-rssi {
	font-size: 24rpx;
	color: #999;
}

.connected-badge {
	font-size: 22rpx;
	color: #4caf50;
	font-weight: 500;
	padding: 4rpx 12rpx;
	background-color: #e8f5e9;
	border-radius: 8rpx;
}

.ip-text {
	font-size: 24rpx;
	color: #4caf50;
	margin-top: 5rpx;
	display: block;
}

.wifi-item.connected {
	background-color: #e8f5e9;
	border: 1rpx solid #c8e6c9;
}

.wifi-select {
	width: 40rpx;
	height: 40rpx;
	display: flex;
	align-items: center;
	justify-content: center;
}

.check-icon {
	font-size: 32rpx;
	color: #007aff;
	font-weight: bold;
}

.scroll-placeholder {
	height: 100rpx;
}

.action-bar {
	position: fixed;
	bottom: 0;
	left: 20rpx;
	right: 20rpx;
	display: flex;
	justify-content: space-between;
	align-items: center;
	padding: 20rpx;
	border-top: 1rpx solid #f0f0f0;
	background-color: #fff;
	border-radius: 0 0 10rpx 10rpx;
	box-shadow: 0 -2rpx 10rpx rgba(0, 0, 0, 0.05);
	z-index: 100;
}

.selected-info {
	font-size: 26rpx;
	color: #666;
}

.connect-btn {
	padding: 15rpx 30rpx;
	background-color: #007aff;
	color: #fff;
	border-radius: 25rpx;
	font-size: 26rpx;
	border: none;
}
</style>
