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

			<!-- WiFi扫描结果列表面板 -->
			<WiFiListPanel
				v-if="showWiFiList"
				:wifiList="wifiList"
				:total="wifiTotal"
				:connectedSSID="wifiConnectState.ssid"
				:connectedIP="wifiConnectState.ip"
				@select="handleWiFiSelect"
				@connect="handleWiFiConnect"
			/>
		</view>

		<!-- WiFi密码输入弹窗 -->
		<WiFiPasswordModal
			:visible="showPasswordModal"
			:ssid="selectedWiFiSSID"
			:connecting="wifiConnectState.isConnecting"
			:connectResult="wifiConnectState.result"
			:connectSuccess="wifiConnectState.success"
			:connectStatusText="wifiConnectState.statusText"
			@close="handlePasswordModalClose"
			@confirm="handleWiFiPasswordConfirm"
		/>
	</view>
</template>

<script setup lang="ts">
import { ref, reactive, onMounted, onUnmounted } from 'vue';
import BLTCommandPanel from '@/components/BLTCommandPanel.vue';
import WiFiListPanel, { WiFiItem } from '@/components/WiFiListPanel.vue';
import WiFiPasswordModal from '@/components/WiFiPasswordModal.vue';
import {
	disconnectDevice,
	sendCommand,
	enableNotify,
	discoverServicesAndCharacteristics,
	CONNECTED_DEVICE_KEY,
} from '@/utils/bluetooth';
import {
	createRequestMessage,
	parseResponseMessage,
	ResponseMessage,
	MSG_ID_ECHO_REQUEST,
	MSG_ID_ECHO_RESPONSE,
	MSG_ID_WIFI_SCAN_RESPONSE,
	MSG_ID_WIFI_SCAN_REQUEST,
	MSG_ID_WIFI_CONNECT_REQUEST,
	MSG_ID_WIFI_CONNECT_RESPONSE,
	MSG_ID_WIFI_STATUS_REQUEST,
	MSG_ID_WIFI_STATUS_RESPONSE,
	WifiScanResponse,
	WifiStatusResponse,
} from '@/utils/bluetooth_msg';

const deviceId = ref('');
const deviceName = ref('蓝牙设备');
const responseList = ref<{ time: string; content: string }[]>([]);
const wifiList = ref<WiFiItem[]>([]);
const wifiTotal = ref(0);
const showWiFiList = ref(false);
const isWifiScanning = ref(false);
const currentWifiPage = ref(0);
const wifiPageSize = 5;
const showPasswordModal = ref(false);
const selectedWiFiSSID = ref('');

// WiFi连接状态枚举（与设备端wifi.h定义一致）
const WIFI_STATUS = {
	DISCONNECTED: 'disconnected', // 未连接
	CONNECTED: 'connected', // 已连接（关联成功）
	CONNECTED_GOT_IP: 'connected_got_ip', // 已获取IP
};

// WiFi连接状态结构体
interface WifiConnectState {
	isConnecting: boolean;
	result: string;
	success: boolean;
	statusText: string;
	currentStatus: string; // 当前状态（DISCONNECTED/CONNECTED/CONNECTED_GOT_IP）
	ssid: string; // 当前连接的SSID
	ip: string; // 获取到的IP地址
	rssi: number; // 信号强度
	failedReason: string; // 失败原因
}

// WiFi轮询状态结构体
interface WifiPollState {
	timer: number | null;
	count: number;
}

// WiFi连接状态
const wifiConnectState = reactive<WifiConnectState>({
	isConnecting: false,
	result: '',
	success: false,
	statusText: '正在连接...',
	currentStatus: WIFI_STATUS.DISCONNECTED,
	ssid: '',
	ip: '',
	rssi: 0,
	failedReason: '',
});

// WiFi轮询状态
const wifiPollState = reactive<WifiPollState>({
	timer: null,
	count: 0,
});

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
	wifiList.value = [];
	wifiTotal.value = 0;
	showWiFiList.value = true;
	return JSON.stringify({ page: 0, size: wifiPageSize });
};
wifiScanHandler.onError = () => {
	isWifiScanning.value = false;
	currentWifiPage.value = 0;
	wifiList.value = [];
	wifiTotal.value = 0;
};

wifiScanHandler.handleResponse = async (
	response: ResponseMessage,
): Promise<string> => {
	console.log('[蓝牙聊天] 处理WiFi扫描响应:', response);
	if (response.msg && typeof response.msg === 'object') {
		const msgData = response.msg as WifiScanResponse;
		const newWifiList = msgData.networks || [];
		const total = msgData.total || newWifiList.length;
		const hasMore = msgData.has_more || false;

		wifiTotal.value = total;

		newWifiList.forEach((wifi) => {
			wifiList.value.push(wifi);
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

			return `📶 WiFi扫描中... (已发现 ${wifiList.value.length}/${total} 个网络)`;
		} else {
			isWifiScanning.value = false;
			currentWifiPage.value = 0;
			return `📶 WiFi扫描完成: 共${total}个网络`;
		}
	} else if (response.err) {
		isWifiScanning.value = false;
		currentWifiPage.value = 0;
		wifiList.value = [];
		wifiTotal.value = 0;
		showWiFiList.value = false;
		uni.showToast({
			title: response.err,
			icon: 'none',
		});
		return `📶 WiFi扫描失败: ${response.err}`;
	}
	isWifiScanning.value = false;
	currentWifiPage.value = 0;
	return `📶 WiFi扫描完成`;
};
wifiScanHandler.isAsync = true;

const wifiConnectHandler: MessageHandler = {} as MessageHandler;
wifiConnectHandler.handleResponse = (response: ResponseMessage): string => {
	console.log('[蓝牙聊天] 处理WiFi连接响应:', response);
	if (response.err) {
		return `📶 WiFi连接失败: ${response.err}`;
	} else if (response.msg) {
		return `📶 WiFi连接成功: ${response.msg}`;
	}
	return `📶 WiFi连接完成`;
};

const wifiStatusHandler: MessageHandler = {} as MessageHandler;
wifiStatusHandler.handleResponse = (response: ResponseMessage): string => {
	console.log('[蓝牙聊天] 处理WiFi状态响应:', response);

	// 从msg字段中获取状态信息
	const msgData = (response.msg as WifiStatusResponse) || {};

	// 更新连接状态信息（与设备端wifi_connection_info_t结构体对应）
	if (msgData.status) {
		wifiConnectState.currentStatus = msgData.status;
	}
	if (msgData.ssid) {
		wifiConnectState.ssid = msgData.ssid;
	}
	if (msgData.ip) {
		wifiConnectState.ip = msgData.ip;
	}
	if (msgData.rssi !== undefined) {
		wifiConnectState.rssi = msgData.rssi;
	}
	if (msgData.failed_reason) {
		wifiConnectState.failedReason = msgData.failed_reason;
	}

	// 如果正在连接中，处理连接结果
	if (wifiConnectState.isConnecting) {
		if (msgData.status === WIFI_STATUS.CONNECTED_GOT_IP) {
			handleWifiConnectSuccess(msgData.ip || '未知');
		} else if (msgData.status === WIFI_STATUS.CONNECTED) {
			// 已关联但未获取IP，继续等待
			wifiConnectState.statusText = '已关联，正在获取IP...';
		} else if (
			msgData.status === WIFI_STATUS.DISCONNECTED &&
			msgData.failed_reason
		) {
			handleWifiConnectFailed(msgData.failed_reason);
		}
	}

	// 根据状态返回显示文本
	if (msgData.status === WIFI_STATUS.CONNECTED_GOT_IP) {
		return `📶 WiFi已连接: ${msgData.ssid} (IP: ${msgData.ip}, 信号: ${msgData.rssi}dBm)`;
	} else if (msgData.status === WIFI_STATUS.CONNECTED) {
		return `📶 WiFi已关联: ${msgData.ssid} (信号: ${msgData.rssi}dBm)`;
	} else if (msgData.status === WIFI_STATUS.DISCONNECTED) {
		const reason = msgData.failed_reason
			? ` (原因: ${msgData.failed_reason})`
			: '';
		return `📶 WiFi已断开${reason}`;
	}
	return `📶 WiFi状态: ${msgData.status}`;
};

const messageHandlers: Record<number, MessageHandler> = {
	[MSG_ID_ECHO_REQUEST]: echoHandler,
	[MSG_ID_WIFI_SCAN_REQUEST]: wifiScanHandler,
	[MSG_ID_WIFI_CONNECT_REQUEST]: wifiConnectHandler,
	[MSG_ID_WIFI_STATUS_REQUEST]: wifiStatusHandler,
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

const handleWiFiSelect = (wifi: WiFiItem) => {
	console.log('[蓝牙聊天] 选择WiFi:', wifi.ssid);
};

const handleWiFiConnect = (ssid: string) => {
	console.log('[蓝牙聊天] 连接WiFi:', ssid);
	selectedWiFiSSID.value = ssid;
	showPasswordModal.value = true;
};

const handleWiFiPasswordConfirm = async (password: string) => {
	console.log('[蓝牙聊天] WiFi密码确认:', password);

	const connectData = {
		ssid: selectedWiFiSSID.value,
		password: password,
	};

	const jsonMessage = createRequestMessage(
		MSG_ID_WIFI_CONNECT_REQUEST,
		JSON.stringify(connectData),
	);
	console.log('[蓝牙聊天] 发送WiFi连接请求:', jsonMessage);

	const result = await sendCommand(deviceId.value, jsonMessage);
	if (!result.success) {
		console.error('[蓝牙聊天] WiFi连接请求发送失败:', result.error);
		uni.showToast({ title: '连接请求发送失败', icon: 'none' });
	} else {
		// 连接请求发送成功，开始轮询
		startWifiPolling();
	}
};

// 开始轮询WiFi连接状态
const startWifiPolling = () => {
	stopWifiPolling();

	wifiConnectState.isConnecting = true;
	wifiConnectState.result = '';
	wifiConnectState.success = false;
	wifiPollState.count = 0;

	wifiPollState.timer = setInterval(() => {
		wifiPollState.count++;
		console.log(`[蓝牙聊天] WiFi轮询第 ${wifiPollState.count} 次`);

		// 更新状态提示
		if (wifiPollState.count <= 3) {
			wifiConnectState.statusText = '正在连接...';
		} else if (wifiPollState.count <= 6) {
			wifiConnectState.statusText = '正在获取IP地址...';
		} else {
			wifiConnectState.statusText = '连接中...';
		}

		// 发送查询WiFi状态请求
		const statusMessage = createRequestMessage(
			MSG_ID_WIFI_STATUS_REQUEST,
			'查询WiFi状态',
		);
		sendCommand(deviceId.value, statusMessage);

		// 超过20次轮询（约20秒）未成功则超时
		if (wifiPollState.count >= 20) {
			handleWifiConnectFailed('连接超时');
		}
	}, 1000) as unknown as number;
};

// 停止轮询
const stopWifiPolling = () => {
	if (wifiPollState.timer) {
		clearInterval(wifiPollState.timer);
		wifiPollState.timer = null;
	}
};

// 处理WiFi连接成功
const handleWifiConnectSuccess = (ip: string) => {
	stopWifiPolling();
	wifiConnectState.isConnecting = false;
	wifiConnectState.success = true;
	wifiConnectState.result = `连接成功！IP: ${ip}`;
	wifiConnectState.ssid = selectedWiFiSSID.value;
	wifiConnectState.ip = ip;
	console.log('[蓝牙聊天] WiFi连接成功:', ip);
};

// 处理WiFi连接失败
const handleWifiConnectFailed = (reason: string) => {
	stopWifiPolling();
	wifiConnectState.isConnecting = false;
	wifiConnectState.success = false;
	wifiConnectState.result = `连接失败: ${reason}`;
	wifiConnectState.ssid = '';
	wifiConnectState.ip = '';
	console.log('[蓝牙聊天] WiFi连接失败:', reason);
};

// 处理密码弹窗关闭
const handlePasswordModalClose = () => {
	stopWifiPolling();
	wifiConnectState.isConnecting = false;
	wifiConnectState.result = '';
	wifiConnectState.success = false;
	wifiConnectState.statusText = '正在连接...';
	showPasswordModal.value = false;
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
	wifiList.value = [];
	wifiTotal.value = 0;
	showWiFiList.value = false;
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
	overflow-y: auto;
}
</style>
