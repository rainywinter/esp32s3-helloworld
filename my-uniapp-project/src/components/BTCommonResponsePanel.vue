<template>
	<view class="response-panel">
		<view class="response-title">📥 设备响应</view>
		<scroll-view class="response-scroll" scroll-y>
			<view v-if="responses.length === 0" class="empty-response">
				<text>暂无响应，选择指令模板发送</text>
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
</template>

<script setup lang="ts">
interface ResponseItem {
	time: string;
	content: string;
}

defineProps<{
	responses: ResponseItem[];
}>();
</script>

<style lang="scss" scoped>
.response-panel {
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
