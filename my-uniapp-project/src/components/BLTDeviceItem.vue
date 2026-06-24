<template>
	<view
		class="device-item"
		@click="handleClick"
		@longpress="(e: TouchEvent) => handleLongPress(e)"
	>
		<view class="device-icon">{{ icon }}</view>
		<view class="device-info">
			<text class="device-name">{{ device.name || '未知设备' }}</text>
			<text class="device-address">{{ device.deviceId }}</text>
			<text class="device-rssi">信号强度: {{ device.RSSI }}dBm</text>
		</view>
		<view class="connect-status">
			<text v-if="isConnected" class="status-connected">{{
				isExpanded ? '收起' : '已连接'
			}}</text>
			<text v-else-if="isConnecting" class="status-connecting">连接中...</text>
			<text v-else class="status-disconnect">点击连接</text>
		</view>
		<view v-if="isConnected" class="expand-icon">
			<text>{{ isExpanded ? '▲' : '▼' }}</text>
		</view>
	</view>
</template>

<script setup lang="ts">
import { computed } from 'vue';
import type { BluetoothDevice } from '@/utils/bluetooth';

const props = defineProps<{
	device: BluetoothDevice;
	isConnected: boolean;
	isConnecting: boolean;
	isExpanded: boolean;
	index: number;
	isInMyDevices: boolean; // 是否在我的设备分组中
}>();

const emit = defineEmits<{
	click: [];
	longpress: [position: { x: number; y: number }]; // 长按事件，传递位置信息
}>();

const icons = ['📱', '🔌', '🎧', '⌚', '🎮', '💻', '🎵', '📻'];

const icon = computed(() => icons[props.index % icons.length]);

const handleClick = () => {
	emit('click');
};

const handleLongPress = (e: TouchEvent) => {
	if (props.isInMyDevices) {
		const touch = e.touches?.[0] || e.changedTouches?.[0];
		if (touch) {
			emit('longpress', { x: touch.clientX, y: touch.clientY });
		}
	}
};
</script>

<style lang="scss" scoped>
.device-item {
	display: flex;
	align-items: center;
	padding: 30rpx;

	&:active {
		background-color: #f8f8f8;
	}
}

.device-icon {
	font-size: 60rpx;
	margin-right: 30rpx;
}

.device-info {
	flex: 1;
	display: flex;
	flex-direction: column;
	gap: 8rpx;
	overflow: hidden;
}

.device-name {
	font-size: 32rpx;
	color: #333;
	font-weight: 500;
	overflow: hidden;
	text-overflow: ellipsis;
	white-space: nowrap;
	max-width: 100%;
}

.device-address {
	font-size: 24rpx;
	color: #999;
	font-family: monospace;
}

.device-rssi {
	font-size: 22rpx;
	color: #666;
}

.connect-status {
	margin-left: 20rpx;
}

.expand-icon {
	font-size: 24rpx;
	color: #999;
	margin-left: 10rpx;
}

.status-disconnect {
	font-size: 26rpx;
	color: #07c160;
	padding: 10rpx 20rpx;
	border: 2rpx solid #07c160;
	border-radius: 30rpx;
}

.status-connecting {
	font-size: 26rpx;
	color: #999;
	padding: 10rpx 20rpx;
}

.status-connected {
	font-size: 26rpx;
	color: #fff;
	background-color: #07c160;
	padding: 10rpx 20rpx;
	border-radius: 30rpx;
}
</style>
