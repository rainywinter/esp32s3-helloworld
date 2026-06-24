<template>
	<view class="command-panel">
		<view class="panel-header">
			<view class="panel-title">📤 发送指令</view>
			<button class="disconnect-btn" @click.stop="handleDisconnect">
				断开连接
			</button>
		</view>
		<view class="input-row">
			<input
				class="command-input"
				v-model="inputValue"
				placeholder="输入指令内容"
				@confirm="handleSend"
			/>
			<button class="send-btn" @click="handleSend">发送</button>
		</view>
		<view class="response-area">
			<view class="response-title">📥 设备响应</view>
			<scroll-view class="response-scroll" scroll-y>
				<view v-if="responses.length === 0" class="empty-response">
					<text>暂无响应，发送指令获取设备时间</text>
				</view>
				<view
					v-for="(item, index) in responses"
					:key="index"
					class="response-item"
				>
					<text class="response-time">{{ item.time }}</text>
					<text class="response-content">{{ item.content }}</text>
				</view>
			</scroll-view>
		</view>
	</view>
</template>

<script setup lang="ts">
import { ref } from 'vue';

interface ResponseItem {
	time: string;
	content: string;
}

defineProps<{
	responses: ResponseItem[];
}>();

const emit = defineEmits<{
	disconnect: [];
	send: [command: string];
}>();

const inputValue = ref('');

const handleDisconnect = () => {
	emit('disconnect');
};

const handleSend = () => {
	if (!inputValue.value.trim()) {
		uni.showToast({ title: '请输入指令', icon: 'none' });
		return;
	}
	emit('send', inputValue.value.trim());
	inputValue.value = '';
};
</script>

<style lang="scss" scoped>
.command-panel {
	background-color: #f9f9f9;
	padding: 20rpx 30rpx 30rpx;
	border-top: 1rpx solid #eee;
	box-sizing: border-box;
}

.panel-header {
	display: flex;
	justify-content: space-between;
	align-items: center;
	margin-bottom: 20rpx;
}

.disconnect-btn {
	font-size: 24rpx;
	color: #ff5252;
	padding: 8rpx 20rpx;
	border: 2rpx solid #ff5252;
	border-radius: 20rpx;
	background-color: transparent;
}

.panel-title {
	font-size: 32rpx;
	font-weight: 600;
	color: #333;
}

.input-row {
	display: flex;
	width: 100%;
	box-sizing: border-box;
}

.command-input {
	flex: 1;
	height: 80rpx;
	padding: 0 20rpx;
	border: 2rpx solid #eee;
	border-radius: 10rpx;
	font-size: 28rpx;
	background-color: #fff;
	box-sizing: border-box;
}

.send-btn {
	width: 140rpx;
	height: 80rpx;
	background-color: #07c160;
	color: #fff;
	border-radius: 10rpx;
	font-size: 28rpx;
	display: flex;
	align-items: center;
	justify-content: center;
	border: none;
	padding: 0;
	margin-left: 20rpx;

	&:active {
		background-color: #06ad56;
	}
}

.response-area {
	margin-top: 30rpx;
}

.response-title {
	font-size: 28rpx;
	font-weight: 500;
	color: #666;
	margin-bottom: 15rpx;
}

.response-scroll {
	height: 300rpx;
	background-color: #fff;
	border-radius: 10rpx;
	padding: 15rpx;
	border: 1rpx solid #eee;
}

.empty-response {
	display: flex;
	align-items: center;
	justify-content: center;
	height: 100%;
	color: #999;
	font-size: 26rpx;
}

.response-item {
	padding: 15rpx 0;
	border-bottom: 1rpx solid #f0f0f0;

	&:last-child {
		border-bottom: none;
	}
}

.response-time {
	font-size: 24rpx;
	color: #999;
	margin-right: 15rpx;
}

.response-content {
	font-size: 28rpx;
	color: #333;
}
</style>
