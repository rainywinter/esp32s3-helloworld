<template>
	<view class="command-panel">
		<view class="panel-header">
			<view class="panel-title">📤 发送指令</view>
			<button class="disconnect-btn" @click.stop="handleDisconnect">
				断开连接
			</button>
		</view>

		<!-- 指令模板选择 -->
		<view class="template-section">
			<view class="template-title">📋 指令模板</view>
			<view class="template-list">
				<view
					v-for="template in commandTemplates"
					:key="template.id"
					class="template-item"
					:class="{ active: selectedTemplate === template.id }"
					@click="selectTemplate(template.id)"
				>
					<text class="template-name">{{ template.name }}</text>
					<text class="template-desc">{{ template.desc }}</text>
				</view>
			</view>
		</view>

		<view class="input-row">
			<input
				class="command-input"
				v-model="inputValue"
				:placeholder="currentPlaceholder"
				@confirm="handleSend"
				:disabled="selectedTemplate === MSG_ID_WIFI_SCAN_REQUEST"
			/>
			<button class="send-btn" @click="handleSend">发送</button>
		</view>
		<view class="response-area">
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
	</view>
</template>

<script setup lang="ts">
import { ref, computed } from 'vue';
import {
	MSG_ID_ECHO_REQUEST,
	MSG_ID_WIFI_SCAN_REQUEST,
} from '@/utils/bluetooth';

interface ResponseItem {
	time: string;
	content: string;
}

interface CommandTemplate {
	id: number;
	name: string;
	desc: string;
	placeholder: string;
}

defineProps<{
	responses: ResponseItem[];
}>();

const emit = defineEmits<{
	disconnect: [];
	send: [command: string, templateId: number];
}>();

const inputValue = ref('');
const selectedTemplate = ref(MSG_ID_ECHO_REQUEST);

// 指令模板定义
const commandTemplates: CommandTemplate[] = [
	{
		id: MSG_ID_ECHO_REQUEST,
		name: '📝 Echo消息',
		desc: '设备将收到的消息原样返回',
		placeholder: '输入要echo的内容',
	},
	{
		id: MSG_ID_WIFI_SCAN_REQUEST,
		name: '🔍 扫描WiFi',
		desc: '扫描本地WiFi网络并返回列表',
		placeholder: '（此模板无需输入内容）',
	},
];

// 当前选中模板的占位符
const currentPlaceholder = computed(() => {
	const template = commandTemplates.find(
		(t) => t.id === selectedTemplate.value,
	);
	return template?.placeholder || '输入指令内容';
});

const selectTemplate = (templateId: number) => {
	selectedTemplate.value = templateId;
	// 如果选择的是WiFi扫描模板，清空输入框
	if (templateId === MSG_ID_WIFI_SCAN_REQUEST) {
		inputValue.value = '';
	}
};

const handleDisconnect = () => {
	emit('disconnect');
};

const handleSend = () => {
	// 如果是WiFi扫描模板，无需输入内容
	if (selectedTemplate.value === MSG_ID_WIFI_SCAN_REQUEST) {
		emit('send', '', MSG_ID_WIFI_SCAN_REQUEST);
		return;
	}

	// 如果是echo模板，需要输入内容
	if (!inputValue.value.trim()) {
		uni.showToast({ title: '请输入消息内容', icon: 'none' });
		return;
	}
	emit('send', inputValue.value.trim(), MSG_ID_ECHO_REQUEST);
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

.template-section {
	margin-bottom: 20rpx;
}

.template-title {
	font-size: 26rpx;
	font-weight: 500;
	color: #666;
	margin-bottom: 15rpx;
}

.template-list {
	display: flex;
	gap: 15rpx;
}

.template-item {
	flex: 1;
	padding: 15rpx;
	background-color: #fff;
	border-radius: 10rpx;
	border: 2rpx solid #eee;
	cursor: pointer;
	transition: all 0.3s;

	&.active {
		border-color: #007aff;
		background-color: #f0f7ff;
	}
}

.template-name {
	display: block;
	font-size: 26rpx;
	font-weight: 600;
	color: #333;
	margin-bottom: 5rpx;
}

.template-desc {
	display: block;
	font-size: 22rpx;
	color: #999;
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
