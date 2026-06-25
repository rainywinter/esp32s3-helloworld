<template>
	<view class="content">
		<BubbleMenu
			:visible="bubbleMenuVisible"
			:position="bubbleMenuPosition"
			@remove="handleBubbleMenuRemove"
		/>
		<scroll-view
			class="scroll-container"
			scroll-y
			:refresher-enabled="true"
			:refresher-triggered="scrollRefresh"
			@refresherrefresh="handleScrollRefresh"
			@scroll="handleScroll"
		>
			<view class="page-content">
				<view class="header-bar">
					<view class="page-title">蓝牙设备列表</view>
					<view class="refresh-btn" @click="handleBtnRefresh">
						<text class="refresh-icon">🔄</text>
						<text class="refresh-text">刷新</text>
					</view>
				</view>
				<view class="device-list" v-if="deviceList.length > 0">
					<!-- 我的设备分组 -->
					<view
						v-if="groupedDevices.myDevices.length > 0"
						class="device-section"
					>
						<view class="section-title">我的设备</view>
						<view
							v-for="(device, index) in groupedDevices.myDevices"
							:key="device.deviceId"
							class="device-group"
						>
							<BLTDeviceItem
								:device="device"
								:index="index"
								:is-connected="connectedDevice === device.deviceId"
								:is-connecting="connectingDevice === device.deviceId"
								:is-expanded="expandedDeviceId === device.deviceId"
								:is-in-my-devices="true"
								@click="handleDeviceClick(device)"
								@longpress="
									(position) => handleDeviceLongPress(device, position)
								"
							/>

							<BLTCommandPanel
								v-if="
									connectedDevice === device.deviceId &&
									expandedDeviceId === device.deviceId
								"
								:responses="responseList"
								@disconnect="handleDisconnect(device.deviceId)"
								@send="handleSendCommand"
							/>
						</view>
					</view>

					<!-- 可用设备分组 -->
					<view
						v-if="groupedDevices.availableDevices.length > 0"
						class="device-section"
					>
						<view class="section-title">可用设备</view>
						<view
							v-for="(device, index) in groupedDevices.availableDevices"
							:key="device.deviceId"
							class="device-group"
						>
							<BLTDeviceItem
								:device="device"
								:index="index"
								:is-connected="connectedDevice === device.deviceId"
								:is-connecting="connectingDevice === device.deviceId"
								:is-expanded="expandedDeviceId === device.deviceId"
								:is-in-my-devices="false"
								@click="handleDeviceClick(device)"
							/>

							<BLTCommandPanel
								v-if="
									connectedDevice === device.deviceId &&
									expandedDeviceId === device.deviceId
								"
								:responses="responseList"
								@disconnect="handleDisconnect(device.deviceId)"
								@send="handleSendCommand"
							/>
						</view>
					</view>
				</view>
				<view class="empty-state" v-else>
					<text class="empty-icon">📡</text>
					<text class="empty-text">未扫描到蓝牙设备</text>
					<text class="empty-hint">请确保蓝牙已开启且附近有可连接设备</text>
				</view>

				<view class="bottom-spacing"></view>
			</view>
		</scroll-view>
	</view>
</template>

<script setup lang="ts">
import { ref, computed, onMounted, onUnmounted, nextTick } from 'vue';
import BLTDeviceItem from '@/components/BLTDeviceItem.vue';
import BLTCommandPanel from '@/components/BLTCommandPanel.vue';
import BubbleMenu from '@/components/BubbleMenu.vue';
import {
	scanBluetoothDevices,
	connectDevice,
	disconnectDevice,
	sendCommand,
	enableNotify,
	discoverServicesAndCharacteristics,
	getConnectedDeviceId,
	BluetoothDevice,
	createRequestMessage,
	parseResponseMessage,
	RequestMessage,
	ResponseMessage,
	MSG_ID_ECHO_REQUEST,
	MSG_ID_ECHO_RESPONSE,
	MSG_ID_WIFI_SCAN_REQUEST,
	MSG_ID_WIFI_SCAN_RESPONSE,
} from '@/utils/bluetooth';

const deviceList = ref<BluetoothDevice[]>([]);
const connectingDevice = ref<string>('');
const connectedDevice = ref<string>('');
const scrollRefresh = ref(false); // 下拉刷新状态
const bubbleMenuVisible = ref(false);
const bubbleMenuPosition = ref({ x: 0, y: 0 });
const deviceToRemove = ref<BluetoothDevice | null>(null);
const btnRefresh = ref(false); // 按钮刷新状态
const responseList = ref<{ time: string; content: string }[]>([]);
const expandedDeviceId = ref<string>('');

const CONNECTED_DEVICE_KEY = 'bluetooth_connected_device';
const RESPONSES_KEY = 'bluetooth_responses';
const CONNECTED_HISTORY_KEY = 'bluetooth_connected_history'; // 连接历史

// 获取已连接过的设备列表
const getConnectedHistory = (): string[] => {
	try {
		const history = uni.getStorageSync(CONNECTED_HISTORY_KEY);
		return history && Array.isArray(history) ? history : [];
	} catch {
		return [];
	}
};

// 添加到连接历史
const addToConnectedHistory = (deviceId: string) => {
	const history = getConnectedHistory();
	if (!history.includes(deviceId)) {
		history.push(deviceId);
		uni.setStorageSync(CONNECTED_HISTORY_KEY, history);
	}
};

// 从连接历史中移除设备
const removeFromConnectedHistory = (deviceId: string) => {
	const history = getConnectedHistory();
	const filtered = history.filter((id) => id !== deviceId);
	uni.setStorageSync(CONNECTED_HISTORY_KEY, filtered);
};

// 分组设备
const groupedDevices = computed(() => {
	const history = getConnectedHistory();
	const myDevices = deviceList.value.filter(
		(device) => history.includes(device.deviceId) || device.isConnected,
	);
	const availableDevices = deviceList.value.filter(
		(device) => !history.includes(device.deviceId) && !device.isConnected,
	);
	return { myDevices, availableDevices };
});

const handleEchoResponse = (response: ResponseMessage): string => {
	console.log('[蓝牙页面] 处理Echo响应:', response);
	if (response.msg) {
		return `🔄 Echo响应: ${response.msg}`;
	}
	return `🔄 Echo响应: 无内容`;
};

const handleWifiScanResponse = (response: ResponseMessage): string => {
	console.log('[蓝牙页面] 处理WiFi扫描响应:', response);
	if (response.msg && Array.isArray(response.msg)) {
		const wifiList = response.msg as { ssid: string; rssi: number }[];
		const total = response.total || wifiList.length;
		const hasMore = response.has_more || false;
		if (wifiList.length === 0) {
			return `📶 WiFi扫描完成: 未发现WiFi网络`;
		}
		const wifiInfo = wifiList
			.map(
				(wifi, index) => `${index + 1}. ${wifi.ssid} (信号: ${wifi.rssi}dBm)`,
			)
			.join('\n');
		return `📶 WiFi扫描完成: 共${total}个网络\n${wifiInfo}${hasMore ? '\n...还有更多网络' : ''}`;
	} else if (response.err) {
		return `📶 WiFi扫描失败: ${response.err}`;
	}
	return `📶 WiFi扫描完成`;
};

const handleUnknownResponse = (response: ResponseMessage): string => {
	console.log('[蓝牙页面] 处理未知响应:', response);
	if (response.err) {
		return `❌ 错误: ${response.err}`;
	} else if (response.msg) {
		return `📤 响应: ${typeof response.msg === 'string' ? response.msg : JSON.stringify(response.msg)}`;
	} else if (response.ack) {
		return `📤 ACK: ${response.ack}`;
	}
	return `📤 未知响应`;
};

const handleDataReceived = (data: string) => {
	const now = new Date();
	const timeStr = `${now.getHours().toString().padStart(2, '0')}:${now.getMinutes().toString().padStart(2, '0')}:${now.getSeconds().toString().padStart(2, '0')}`;

	const response = parseResponseMessage(data);
	let displayContent = data;

	if (response) {
		switch (response.id) {
			case MSG_ID_ECHO_RESPONSE:
				displayContent = handleEchoResponse(response);
				break;
			case MSG_ID_WIFI_SCAN_RESPONSE:
				displayContent = handleWifiScanResponse(response);
				break;
			default:
				displayContent = handleUnknownResponse(response);
				break;
		}
	}

	responseList.value.push({
		time: timeStr,
		content: displayContent,
	});
	console.log('[蓝牙页面] 收到数据:', data);
};

const handleScrollRefresh = async () => {
	// 步骤1: 确保刷新动画显示（设置triggered为true）
	scrollRefresh.value = true;

	try {
		// 步骤2: 执行刷新逻辑（扫描蓝牙设备）
		console.log('[下拉刷新] 开始扫描蓝牙设备');
		await performScan();
		console.log('[下拉刷新] 扫描完成');
	} finally {
		// 步骤3: 刷新完成后关闭动画（设置triggered为false）
		scrollRefresh.value = false;
		console.log('[下拉刷新] 刷新动画已关闭');
	}
};

const handleBtnRefresh = async () => {
	console.log('[按钮刷新] 开始扫描蓝牙设备');

	if (btnRefresh.value || scrollRefresh.value) {
		uni.showToast({ title: '正在扫描中...', icon: 'none' });
		return;
	}

	btnRefresh.value = true;

	try {
		await performScan();
		uni.showToast({ title: '刷新完成', icon: 'success' });
	} catch (err) {
		console.error('[按钮刷新] 刷新失败:', err);
		uni.showToast({ title: '刷新失败', icon: 'none' });
	} finally {
		btnRefresh.value = false;
	}
};

const performScan = async () => {
	const result = await scanBluetoothDevices();

	if (result.success) {
		deviceList.value = result.devices;
		uni.setStorageSync('bluetoothDevices', result.devices);
		console.log('[扫描] 扫描成功，发现设备:', result.devices.length);
	} else {
		console.error('[扫描] 扫描失败:', result.error);
		uni.showModal({
			title: '扫描失败',
			content: `错误码: ${result.error?.errCode}\n错误信息: ${result.error?.errMsg || '未知错误'}`,
			showCancel: false,
		});
	}
};

const handleDeviceClick = (device: BluetoothDevice) => {
	if (connectedDevice.value === device.deviceId) {
		if (expandedDeviceId.value === device.deviceId) {
			expandedDeviceId.value = '';
		} else {
			expandedDeviceId.value = device.deviceId;
		}
		return;
	}

	if (expandedDeviceId.value) {
		expandedDeviceId.value = '';
	}

	if (connectingDevice.value) {
		uni.showToast({ title: '请等待当前连接完成', icon: 'none' });
		return;
	}

	handleConnect(device.deviceId);
};

const handleDeviceLongPress = (
	device: BluetoothDevice,
	position: { x: number; y: number },
) => {
	const sysInfo = uni.getSystemInfoSync();
	const screenWidth = sysInfo.windowWidth;
	const screenHeight = sysInfo.windowHeight;

	// 菜单尺寸
	const menuWidth = 80; // px
	const menuHeight = 60; // px
	const arrowHeight = 10; // px

	// 计算菜单位置：在长按位置稍偏上（向上偏移20px）
	let menuX = position.x - menuWidth / 2;
	let menuY = position.y - menuHeight - arrowHeight - 20;

	// 屏幕边缘适配
	// 左边边界
	if (menuX < 10) {
		menuX = 10;
	}
	// 右边边界
	if (menuX + menuWidth > screenWidth - 10) {
		menuX = screenWidth - menuWidth - 10;
	}
	// 顶部边界（确保菜单不会超出屏幕顶部）
	if (menuY < 50) {
		menuY = 50;
	}
	// 底部边界（确保菜单不会超出屏幕底部）
	if (menuY + menuHeight > screenHeight - 50) {
		// 如果底部空间不够，菜单显示在长按位置下方
		menuY = position.y + 20;
	}

	bubbleMenuPosition.value = {
		x: menuX,
		y: menuY,
	};

	deviceToRemove.value = device;
	bubbleMenuVisible.value = true;
};

const handleBubbleMenuClose = () => {
	bubbleMenuVisible.value = false;
	deviceToRemove.value = null;
};

const handleScroll = () => {
	// 滑动时关闭气泡菜单
	if (bubbleMenuVisible.value) {
		handleBubbleMenuClose();
	}
};

const handleBubbleMenuRemove = async () => {
	if (deviceToRemove.value) {
		const deviceId = deviceToRemove.value.deviceId;

		// 如果当前处于连接状态，先断开连接
		if (connectedDevice.value === deviceId) {
			try {
				await disconnectDevice(deviceId);
				connectedDevice.value = '';
				expandedDeviceId.value = '';
				clearConnectionState();
			} catch (err) {
				console.error('[移除设备] 断开连接失败:', err);
			}
		}

		// 从连接历史中移除
		removeFromConnectedHistory(deviceId);

		// 更新设备列表中的连接状态
		const deviceIndex = deviceList.value.findIndex(
			(d) => d.deviceId === deviceId,
		);
		if (deviceIndex !== -1) {
			deviceList.value[deviceIndex].isConnected = false;
			deviceList.value = [...deviceList.value];
		}

		uni.showToast({ title: '已移除', icon: 'success' });
	}
	// 关闭菜单
	bubbleMenuVisible.value = false;
	deviceToRemove.value = null;
};

const saveConnectionState = (deviceId: string) => {
	console.log('[蓝牙页面] 保存连接状态:', deviceId);
	uni.setStorageSync(CONNECTED_DEVICE_KEY, deviceId);
};

const clearConnectionState = () => {
	console.log('[蓝牙页面] 清除连接状态');
	uni.removeStorageSync(CONNECTED_DEVICE_KEY);
	uni.removeStorageSync(RESPONSES_KEY);
};

const handleConnect = async (deviceId: string) => {
	connectingDevice.value = deviceId;

	const result = await connectDevice(deviceId);
	connectingDevice.value = '';

	if (result.success) {
		connectedDevice.value = deviceId;
		responseList.value = [];

		try {
			const discoverSuccess =
				await discoverServicesAndCharacteristics(deviceId);
			if (!discoverSuccess) {
				uni.showModal({
					title: '连接失败',
					content: '未找到目标服务或特征',
					showCancel: false,
				});
				await disconnectDevice(deviceId);
				connectedDevice.value = '';
				return;
			}

			await enableNotify(deviceId, handleDataReceived);
			console.log('[蓝牙页面] 数据监听已开启');
			uni.showToast({ title: '连接成功', icon: 'success' });

			// 保存连接状态
			saveConnectionState(deviceId);

			// 添加到连接历史
			addToConnectedHistory(deviceId);

			// 更新设备列表中的连接状态，触发分组更新
			const deviceIndex = deviceList.value.findIndex(
				(d) => d.deviceId === deviceId,
			);
			if (deviceIndex !== -1) {
				deviceList.value[deviceIndex].isConnected = true;
				// 触发数组更新
				deviceList.value = [...deviceList.value];
			}
		} catch (err) {
			console.error('[蓝牙页面] 初始化失败:', err);
			await disconnectDevice(deviceId);
			connectedDevice.value = '';
			uni.showToast({ title: '初始化失败', icon: 'none' });
		}
	} else {
		if (result.error?.errCode === 10008) {
			uni.showModal({
				title: '连接失败',
				content: '设备未开启或不在范围内',
				showCancel: false,
			});
		} else {
			uni.showModal({
				title: '连接失败',
				content: '请检查设备是否可连接',
				showCancel: false,
			});
		}
	}
};

const handleDisconnect = async (deviceId: string) => {
	await disconnectDevice(deviceId);
	connectedDevice.value = '';
	expandedDeviceId.value = '';
	responseList.value = [];
	clearConnectionState();
	uni.showToast({ title: '已断开连接', icon: 'none' });
};

const handleSendCommand = async (command: string, templateId: number) => {
	console.log('[蓝牙页面] handleSendCommand 开始 ===================');
	console.log('[蓝牙页面] 连接的设备ID:', connectedDevice.value);
	console.log('[蓝牙页面] 输入的命令:', command);
	console.log('[蓝牙页面] 模板ID:', templateId);

	if (!connectedDevice.value) {
		console.log('[蓝牙页面] 错误: 未连接设备');
		uni.showToast({ title: '请先连接设备', icon: 'none' });
		return;
	}

	// 根据模板ID处理不同的指令
	let messageContent: string | any[] = command.trim();

	// WiFi扫描指令不需要消息内容
	if (templateId === MSG_ID_WIFI_SCAN_REQUEST) {
		messageContent = '';
	} else if (!messageContent) {
		console.log('[蓝牙页面] 错误: 命令为空');
		uni.showToast({ title: '请输入消息内容', icon: 'none' });
		return;
	}

	// 生成JSON格式的请求消息
	const jsonMessage = createRequestMessage(templateId, messageContent);
	console.log('[蓝牙页面] 生成的JSON消息:', jsonMessage);
	console.log('[蓝牙页面] JSON消息长度:', jsonMessage.length);

	console.log('[蓝牙页面] 准备调用 sendCommand...');
	const result = await sendCommand(connectedDevice.value, jsonMessage);

	if (result.success) {
		console.log('[蓝牙页面] 消息发送成功');
	} else {
		console.error('[蓝牙页面] 消息发送失败:', result.error);
		uni.showToast({ title: '发送失败', icon: 'none' });
	}

	console.log('[蓝牙页面] handleSendCommand 完成 ===================');
};

const restoreConnectionState = async () => {
	console.log('[蓝牙页面] 尝试恢复连接状态');

	try {
		// 获取保存的连接状态
		const savedDeviceId = uni.getStorageSync(CONNECTED_DEVICE_KEY);
		if (!savedDeviceId) {
			console.log('[蓝牙页面] 没有保存的连接状态');
			return;
		}

		console.log('[蓝牙页面] 发现保存的设备ID:', savedDeviceId);

		// 检查蓝牙是否仍处于连接状态
		const currentDeviceId = await getConnectedDeviceId();
		if (!currentDeviceId || currentDeviceId !== savedDeviceId) {
			console.log('[蓝牙页面] 设备已断开连接，清除保存的状态');
			clearConnectionState();
			return;
		}

		console.log('[蓝牙页面] 设备仍处于连接状态，恢复状态');
		connectedDevice.value = savedDeviceId;
		expandedDeviceId.value = savedDeviceId;

		// 恢复响应列表
		try {
			const savedResponses = uni.getStorageSync(RESPONSES_KEY);
			if (savedResponses && Array.isArray(savedResponses)) {
				responseList.value = savedResponses;
			}
		} catch (e) {
			console.error('[蓝牙页面] 恢复响应列表失败:', e);
		}

		// 重新开启数据监听
		try {
			await enableNotify(savedDeviceId, handleDataReceived);
			console.log('[蓝牙页面] 数据监听已重新开启');
		} catch (err) {
			console.error('[蓝牙页面] 重新开启监听失败:', err);
			// 如果监听开启失败，不清除状态，可能只是暂时的问题
		}
	} catch (err) {
		console.error('[蓝牙页面] 恢复连接状态失败:', err);
	}
};

const saveResponses = () => {
	console.log('[蓝牙页面] 保存响应列表');
	uni.setStorageSync(RESPONSES_KEY, responseList.value);
};

const loadSavedDevices = (): boolean => {
	console.log('[蓝牙页面] 尝试加载保存的设备列表');
	try {
		const savedDevices = uni.getStorageSync('bluetoothDevices');
		console.log('[蓝牙页面] 从存储读取到:', savedDevices);

		if (
			savedDevices &&
			Array.isArray(savedDevices) &&
			savedDevices.length > 0
		) {
			deviceList.value = savedDevices;
			console.log(
				'[蓝牙页面] ✅ 成功加载保存的设备列表，数量:',
				savedDevices.length,
			);
			return true;
		}

		console.log('[蓝牙页面] ❌ 没有保存的设备列表或列表为空');
		return false;
	} catch (e) {
		console.error('[蓝牙页面] ❌ 获取设备数据失败:', e);
		return false;
	}
};

const autoScanIfNeeded = async (): Promise<void> => {
	console.log(
		'[蓝牙页面] 检查是否需要自动扫描，当前设备数量:',
		deviceList.value.length,
	);

	// 如果没有保存的设备列表，自动进行一次扫描
	if (deviceList.value.length === 0) {
		console.log('[蓝牙页面] ⚡ 没有设备，开始自动扫描');
		await handleScrollRefresh();
	} else {
		console.log('[蓝牙页面] ✅ 已有设备列表，跳过自动扫描');
	}
};

onMounted(async () => {
	console.log('[蓝牙页面] ===== 页面开始加载 =====');

	// 优先加载保存的设备列表
	loadSavedDevices();

	// 如果没有设备，自动扫描一次
	await autoScanIfNeeded();

	// 尝试恢复连接状态
	await restoreConnectionState();

	console.log('[蓝牙页面] ===== 页面加载完成 =====');
	console.log('[蓝牙页面] 最终设备列表数量:', deviceList.value.length);
	console.log('[蓝牙页面] 当前连接设备:', connectedDevice.value);
});

onUnmounted(() => {
	// 保存响应列表
	saveResponses();
});
</script>

<style>
.content {
	min-height: 100vh;
	background-color: #f5f5f5;
}

.scroll-container {
	height: 100vh;
}

.page-content {
	padding: 30rpx;
}

.header-bar {
	display: flex;
	justify-content: space-between;
	align-items: center;
	margin-bottom: 40rpx;
}

.page-title {
	font-size: 40rpx;
	font-weight: bold;
	color: #333;
}

.refresh-btn {
	display: flex;
	align-items: center;
	gap: 8rpx;
	padding: 16rpx 24rpx;
	background-color: #007aff;
	border-radius: 32rpx;
	color: #fff;
	font-size: 28rpx;
}

.refresh-icon {
	font-size: 32rpx;
}

.refresh-text {
	font-size: 28rpx;
}

.device-list {
	display: flex;
	flex-direction: column;
	gap: 30rpx;
}

.device-section {
	display: flex;
	flex-direction: column;
	gap: 15rpx;
}

.section-title {
	font-size: 28rpx;
	font-weight: 600;
	color: #666;
	padding-left: 10rpx;
	margin-bottom: 5rpx;
}

.device-group {
	border-radius: 20rpx;
	overflow: hidden;
	background-color: #fff;
	box-shadow: 0 4rpx 20rpx rgba(0, 0, 0, 0.05);
}

.empty-state {
	display: flex;
	flex-direction: column;
	align-items: center;
	justify-content: center;
	padding-top: 200rpx;
}

.empty-icon {
	font-size: 120rpx;
	margin-bottom: 30rpx;
}

.empty-text {
	font-size: 34rpx;
	color: #666;
	margin-bottom: 15rpx;
}

.empty-hint {
	font-size: 26rpx;
	color: #999;
}

.bottom-spacing {
	height: 60rpx;
}
</style>
