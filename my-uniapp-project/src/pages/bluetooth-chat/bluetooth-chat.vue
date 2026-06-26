<template>
	<view class="chat-page">
		<view class="chat-header">
			<view class="back-btn" @click="handleBack">
				<text>← 返回</text>
			</view>
			<view class="device-name">{{ deviceName }}</view>
			<view class="disconnect-btn" @click="handleDisconnect">
				<text>断开连接</text>
			</view>
		</view>

		<view class="chat-content">
			<BLTCommandPanel
				:responses="responseList"
				@disconnect="handleDisconnect"
				@send="handleSendCommand"
			/>
		</view>
	</view>
</template>

<script setup lang="ts">
import { ref, onMounted, onUnmounted } from 'vue';
import BLTCommandPanel from '@/components/BLTCommandPanel.vue';
import {
	disconnectDevice,
	sendCommand,
	enableNotify,
	discoverServicesAndCharacteristics,
	createRequestMessage,
	parseResponseMessage,
	ResponseMessage,
	MSG_ID_ECHO_REQUEST,
	MSG_ID_ECHO_RESPONSE,
	MSG_ID_WIFI_SCAN_RESPONSE,
	MSG_ID_WIFI_SCAN_REQUEST,
	CONNECTED_DEVICE_KEY,
} from '@/utils/bluetooth';

const deviceId = ref('');
const deviceName = ref('蓝牙设备');
const responseList = ref<{ time: string; content: string }[]>([]);
const accumulatedWifiList = ref<{ ssid: string; rssi: number }[]>([]);
const isWifiScanning = ref(false);
const currentWifiPage = ref(0);
const wifiPageSize = 5;

interface MessageHandler {
	prepareRequest?: (command: string) => string | any[];
	handleResponse: (response: ResponseMessage) => string | Promise<string>;
	onError?: () => void;
	isAsync?: boolean;
}

const echoHandler: MessageHandler = {} as MessageHandler;
echoHandler.prepareRequest = (command: string) => command.trim();
echoHandler.handleResponse = (response: ResponseMessage): string => {
	console.log('[蓝牙聊天] 处理Echo响应:', response);
	if (response.msg) {
		return `🔄 Echo响应: ${response.msg}`;
	}
	return `🔄 Echo响应: 无内容`;
};

const wifiScanHandler: MessageHandler = {} as MessageHandler;
wifiScanHandler.prepareRequest = () => {
	if (isWifiScanning.value) {
		throw new Error('正在扫描中，请等待');
	}
	isWifiScanning.value = true;
	currentWifiPage.value = 0;
	accumulatedWifiList.value = [];
	return JSON.stringify({ page: 0, size: wifiPageSize });
};
wifiScanHandler.onError = () => {
	isWifiScanning.value = false;
	currentWifiPage.value = 0;
	accumulatedWifiList.value = [];
};

wifiScanHandler.handleResponse = async (
	response: ResponseMessage,
): Promise<string> => {
	console.log('[蓝牙聊天] 处理WiFi扫描响应:', response);
	if (response.msg && Array.isArray(response.msg)) {
		const wifiList = response.msg as { ssid: string; rssi: number }[];
		const total = response.total || wifiList.length;
		const hasMore = response.has_more || false;

		wifiList.forEach((wifi) => {
			accumulatedWifiList.value.push({
				ssid: wifi.ssid,
				rssi: wifi.rssi,
			});
		});

		if (hasMore) {
			currentWifiPage.value++;
			console.log(
				`[蓝牙聊天] WiFi扫描还有更多数据，请求第${currentWifiPage.value}页...`,
			);

			const currentPageNum = currentWifiPage.value;
			setTimeout(async () => {
				const pageParams = JSON.stringify({
					page: currentPageNum,
					size: wifiPageSize,
				});
				const jsonMessage = createRequestMessage(
					MSG_ID_WIFI_SCAN_REQUEST,
					pageParams,
				);
				const result = await sendCommand(deviceId.value, jsonMessage);
				if (!result.success) {
					console.error('[蓝牙聊天] 请求更多WiFi数据失败:', result.error);
					isWifiScanning.value = false;
					currentWifiPage.value = 0;
				}
			}, 100);

			const currentWifiInfo = wifiList
				.map(
					(wifi, index) =>
						`${accumulatedWifiList.value.length - wifiList.length + index + 1}. ${wifi.ssid} (信号: ${wifi.rssi}dBm)`,
				)
				.join('\n');
			return `📶 WiFi扫描中 (第${currentPageNum + 1}页):\n${currentWifiInfo}\n已发现 ${accumulatedWifiList.value.length}/${total} 个网络...`;
		} else {
			isWifiScanning.value = false;
			currentWifiPage.value = 0;
			const finalList = accumulatedWifiList.value;
			accumulatedWifiList.value = [];

			if (finalList.length === 0) {
				return `📶 WiFi扫描完成: 未发现WiFi网络`;
			}
			const currentWifiInfo = wifiList
				.map(
					(wifi, index) =>
						`${accumulatedWifiList.value.length - wifiList.length + index + 1}. ${wifi.ssid} (信号: ${wifi.rssi}dBm)`,
				)
				.join('\n');
			return `📶 WiFi扫描完成: 共${total}个网络\n${currentWifiInfo}`;
		}
	} else if (response.err) {
		isWifiScanning.value = false;
		currentWifiPage.value = 0;
		accumulatedWifiList.value = [];
		return `📶 WiFi扫描失败: ${response.err}`;
	}
	isWifiScanning.value = false;
	currentWifiPage.value = 0;
	return `📶 WiFi扫描完成`;
};
wifiScanHandler.isAsync = true;

const messageHandlers: Record<number, MessageHandler> = {
	[MSG_ID_ECHO_REQUEST]: echoHandler,
	[MSG_ID_WIFI_SCAN_REQUEST]: wifiScanHandler,
};

const handleUnknownResponse = (response: ResponseMessage): string => {
	console.log('[蓝牙聊天] 处理未知响应:', response);
	if (response.err) {
		return `❌ 错误: ${response.err}`;
	} else if (response.msg) {
		return `📤 响应: ${typeof response.msg === 'string' ? response.msg : JSON.stringify(response.msg)}`;
	} else if (response.ack) {
		return `📤 ACK: ${response.ack}`;
	}
	return `📤 未知响应`;
};

const getResponseId = (requestId: number): number => requestId + 1;

const handleDataReceived = async (data: string) => {
	const now = new Date();
	const timeStr = `${now.getHours().toString().padStart(2, '0')}:${now.getMinutes().toString().padStart(2, '0')}:${now.getSeconds().toString().padStart(2, '0')}`;

	const response = parseResponseMessage(data);
	let displayContent = data;

	if (response) {
		const requestId = response.id - 1;
		const handler = messageHandlers[requestId];

		if (handler) {
			console.log(`[蓝牙聊天] 使用消息处理器处理响应, requestId=${requestId}`);
			displayContent = await handler.handleResponse(response);
		} else {
			displayContent = handleUnknownResponse(response);
		}
	}

	responseList.value.push({
		time: timeStr,
		content: displayContent,
	});
	console.log('[蓝牙聊天] 收到数据:', data);
};

const handleBack = () => {
	uni.navigateBack();
};

const handleDisconnect = async () => {
	console.log('[蓝牙聊天] 开始断开连接');

	try {
		await disconnectDevice(deviceId.value);
		console.log('[蓝牙聊天] 蓝牙连接已断开');
	} catch (err) {
		console.error('[蓝牙聊天] 断开连接过程中出错:', err);
	}

	responseList.value = [];
	uni.removeStorageSync(CONNECTED_DEVICE_KEY);
	console.log('[蓝牙聊天] 已清除连接状态');

	await new Promise((resolve) => setTimeout(resolve, 1000));

	uni.showToast({ title: '已断开连接', icon: 'none' });
	setTimeout(() => {
		uni.navigateBack();
	}, 500);
};

const handleSendCommand = async (command: string, templateId: number) => {
	console.log('[蓝牙聊天] 发送指令:', command, templateId);

	const handler = messageHandlers[templateId];

	let messageContent: string | any[] = command.trim();

	if (handler && handler.prepareRequest) {
		try {
			messageContent = handler.prepareRequest(command);
		} catch (err) {
			console.error('[蓝牙聊天] 准备请求失败:', err);
			uni.showToast({ title: '请求准备失败', icon: 'none' });
			return;
		}
	} else if (!messageContent) {
		uni.showToast({ title: '请输入消息内容', icon: 'none' });
		return;
	}

	const jsonMessage = createRequestMessage(templateId, messageContent);
	console.log('[蓝牙聊天] 生成的JSON消息:', jsonMessage);

	const result = await sendCommand(deviceId.value, jsonMessage);

	if (!result.success) {
		console.error('[蓝牙聊天] 发送失败:', result.error);
		uni.showToast({ title: '发送失败', icon: 'none' });

		if (handler && handler.onError) {
			try {
				handler.onError();
			} catch (err) {
				console.error('[蓝牙聊天] 处理器错误回调执行失败:', err);
			}
		}
	}
};

onMounted(async () => {
	const pages = getCurrentPages();
	const currentPage = pages[pages.length - 1];

	let deviceIdParam = '';
	let deviceNameParam = '蓝牙设备';

	if (currentPage && (currentPage as any).options) {
		deviceIdParam = (currentPage as any).options.deviceId || '';
		deviceNameParam = decodeURIComponent(
			(currentPage as any).options.deviceName || '蓝牙设备',
		);
	} else if (
		currentPage &&
		(currentPage as any).$page &&
		(currentPage as any).$page.options
	) {
		deviceIdParam = (currentPage as any).$page.options.deviceId || '';
		deviceNameParam = decodeURIComponent(
			(currentPage as any).$page.options.deviceName || '蓝牙设备',
		);
	}

	deviceId.value = deviceIdParam;
	deviceName.value = deviceNameParam;

	console.log('[蓝牙聊天] 页面加载，设备ID:', deviceId.value);
	console.log('[蓝牙聊天] 页面加载，设备名称:', deviceName.value);

	if (!deviceId.value) {
		uni.showToast({ title: '设备信息无效', icon: 'none' });
		setTimeout(() => {
			uni.navigateBack();
		}, 1500);
		return;
	}

	try {
		const discoverSuccess = await discoverServicesAndCharacteristics(
			deviceId.value,
		);
		if (!discoverSuccess) {
			uni.showModal({
				title: '连接失败',
				content: '未找到目标服务或特征',
				showCancel: false,
			});
			await disconnectDevice(deviceId.value);
			setTimeout(() => {
				uni.navigateBack();
			}, 1500);
			return;
		}

		await enableNotify(deviceId.value, handleDataReceived);
		console.log('[蓝牙聊天] 数据监听已开启');
	} catch (err) {
		console.error('[蓝牙聊天] 初始化失败:', err);
		uni.showToast({ title: '初始化失败', icon: 'none' });
	}
});

onUnmounted(() => {
	console.log('[蓝牙聊天] 页面卸载');
});
</script>

<style lang="scss" scoped>
.chat-page {
	min-height: 100vh;
	background-color: #f5f5f5;
	display: flex;
	flex-direction: column;
}

.chat-header {
	display: flex;
	align-items: center;
	justify-content: space-between;
	padding: 20rpx 30rpx;
	background-color: #fff;
	border-bottom: 1rpx solid #eee;
}

.back-btn {
	padding: 10rpx 20rpx;
	font-size: 28rpx;
	color: #007aff;
}

.device-name {
	font-size: 32rpx;
	font-weight: 600;
	color: #333;
}

.disconnect-btn {
	padding: 10rpx 20rpx;
	font-size: 26rpx;
	color: #ff5252;
	border: 2rpx solid #ff5252;
	border-radius: 20rpx;
}

.chat-content {
	flex: 1;
	padding: 20rpx;
}
</style>
