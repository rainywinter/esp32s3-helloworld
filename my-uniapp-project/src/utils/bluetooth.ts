import { stringToArrayBuffer, arrayBufferToString } from './utf8';

// 消息ID常量定义
export const MSG_ID_ECHO_REQUEST = 1; // echo请求
export const MSG_ID_ECHO_RESPONSE = 2; // echo响应
export const MSG_ID_WIFI_SCAN_REQUEST = 3; // WiFi扫描请求
export const MSG_ID_WIFI_SCAN_RESPONSE = 4; // WiFi扫描响应
export const MSG_ID_WIFI_CONNECT_REQUEST = 5; // WiFi连接请求
export const MSG_ID_WIFI_CONNECT_RESPONSE = 6; // WiFi连接响应
export const MSG_ID_WIFI_STATUS_REQUEST = 7; // WiFi状态查询请求
export const MSG_ID_WIFI_STATUS_RESPONSE = 8; // WiFi状态查询响应

// 存储键常量定义
export const CONNECTED_DEVICE_KEY = 'bluetooth_connected_device';

export interface BluetoothDevice {
	name: string;
	deviceId: string;
	RSSI: number;
	advertisData?: ArrayBuffer;
	isConnected?: boolean;
	source?: 'scanned' | 'connected';
}

export interface ScanResult {
	success: boolean;
	devices: BluetoothDevice[];
	error?: {
		errCode: number;
		errMsg: string;
	};
}

// JSON消息协议定义
export interface RequestMessage {
	seq: number; // 序号，值为当前时间戳
	id: number; // 消息ID，区分不同的消息类型
	msg: string | any[]; // 消息体，字符串或字节数组
}

export interface ResponseMessage {
	ack: number; // 对应发送方的seq
	id: number; // 响应消息ID（请求ID+1）
	err?: string; // 错误信息（可选）
	msg?: string | any[]; // 响应消息体（可选）
	total?: number; // WiFi扫描总数（可选）
	has_more?: boolean; // 是否有更多数据（可选）
	// WiFi状态相关字段
	status?: string; // 连接状态 (disconnected/connected/connected_got_ip)
	ssid?: string; // WiFi名称
	ip?: string; // IP地址
	rssi?: number; // 信号强度
	failed_reason?: string; // 失败原因
}

const openBluetoothAdapter = (): Promise<void> => {
	return new Promise((resolve, reject) => {
		uni.openBluetoothAdapter({
			success: () => {
				console.log('[蓝牙工具] 蓝牙适配器初始化成功');
				resolve();
			},
			fail: (err) => {
				console.error('[蓝牙工具] 蓝牙适配器初始化失败:', err);

				if (err.errCode === 10001) {
					uni.showModal({
						title: '蓝牙未开启',
						content: '请在系统设置中开启蓝牙后重试',
						showCancel: false,
					});
				}
				reject(err);
			},
		});
	});
};

const startDiscovery = (): Promise<void> => {
	return new Promise((resolve, reject) => {
		uni.startBluetoothDevicesDiscovery({
			allowDuplicatesKey: true,
			services: [],
			success: () => {
				console.log('[蓝牙工具] 开始扫描成功');
				resolve();
			},
			fail: (err) => {
				console.error('[蓝牙工具] 开始扫描失败:', err);

				if (err.errCode === 10003) {
					uni.showModal({
						title: '扫描失败',
						content: '蓝牙适配器未开启',
						showCancel: false,
					});
				} else if (err.errCode === 10004) {
					uni.showModal({
						title: '扫描失败',
						content: '系统不支持蓝牙功能',
						showCancel: false,
					});
				} else if (err.errCode === 10005) {
					uni.showModal({
						title: '扫描失败',
						content: '蓝牙适配器错误，请重启蓝牙后重试',
						showCancel: false,
					});
				}
				reject(err);
			},
		});
	});
};

const stopDiscovery = (): Promise<void> => {
	return new Promise((resolve, reject) => {
		uni.stopBluetoothDevicesDiscovery({
			success: () => {
				console.log('[蓝牙工具] 停止扫描成功');
				resolve();
			},
			fail: (err) => {
				console.error('[蓝牙工具] 停止扫描失败:', err);
				reject(err);
			},
		});
	});
};

const getDevices = (): Promise<BluetoothDevice[]> => {
	return new Promise((resolve, reject) => {
		uni.getBluetoothDevices({
			success: (res) => {
				console.log('[蓝牙工具] 获取设备成功，数量:', res.devices.length);
				const devices = res.devices.map((device: any) => ({
					name: device.name || '未知设备',
					deviceId: device.deviceId,
					RSSI: device.RSSI,
					advertisData: device.advertisData,
					isConnected: false,
					source: 'scanned' as const,
				}));
				resolve(devices);
			},
			fail: (err) => {
				console.error('[蓝牙工具] 获取设备失败:', err);
				reject(err);
			},
		});
	});
};

const getConnectedDevices = async (): Promise<BluetoothDevice[]> => {
	try {
		// 确保蓝牙适配器已初始化
		await openBluetoothAdapter();
	} catch (err) {
		// 如果初始化失败（比如蓝牙未开启），返回空数组
		console.warn('[蓝牙工具] 蓝牙适配器初始化失败，无法获取已连接设备:', err);
		return [];
	}

	return new Promise((resolve) => {
		uni.getConnectedBluetoothDevices({
			services: [],
			success: (res) => {
				console.log('[蓝牙工具] 获取已连接设备成功，数量:', res.devices.length);
				const devices = res.devices.map((device: any) => ({
					name: device.name || '未知设备',
					deviceId: device.deviceId,
					RSSI: device.RSSI,
					advertisData: device.advertisData,
					isConnected: true,
					source: 'connected' as const,
				}));
				resolve(devices);
			},
			fail: (err) => {
				console.error('[蓝牙工具] 获取已连接设备失败:', err);
				resolve([]);
			},
		});
	});
};

const delay = (ms: number): Promise<void> => {
	return new Promise((resolve) => setTimeout(resolve, ms));
};

export const scanBluetoothDevices = async (
	timeout: number = 3000,
): Promise<ScanResult> => {
	console.log('[蓝牙工具] 开始扫描蓝牙设备');

	try {
		await openBluetoothAdapter();
		const connectedDevices = await getConnectedDevices();
		await startDiscovery();
		await delay(timeout);
		await stopDiscovery();
		const discoveredDevices = await getDevices();

		const allDevices = [...connectedDevices];

		discoveredDevices.forEach((device) => {
			const exists = allDevices.some((d) => d.deviceId === device.deviceId);
			if (!exists) {
				allDevices.push(device);
			}
		});

		console.log('[蓝牙工具] 扫描完成，设备总数:', allDevices.length);
		allDevices.forEach((device, index) => {
			console.log(`[蓝牙工具] 设备${index + 1}:`, {
				name: device.name,
				deviceId: device.deviceId,
				RSSI: device.RSSI,
				isConnected: device.isConnected,
			});
		});

		if (allDevices.length === 0) {
			uni.showToast({
				title: '未发现蓝牙设备',
				icon: 'none',
				duration: 2000,
			});
		}

		return {
			success: true,
			devices: allDevices,
		};
	} catch (err: any) {
		console.error('[蓝牙工具] 扫描失败:', err);

		if (err.errCode === 10001 || err.errCode === 10003) {
			return {
				success: false,
				devices: [],
				error: err,
			};
		}

		uni.showModal({
			title: '扫描失败',
			content: '无法扫描蓝牙设备，请检查蓝牙是否开启，并确保位置权限已授予',
			showCancel: false,
		});

		return {
			success: false,
			devices: [],
			error: err,
		};
	}
};

export const connectDevice = async (
	deviceId: string,
): Promise<{
	success: boolean;
	error?: { errCode: number; errMsg: string };
}> => {
	console.log('[蓝牙工具] 尝试连接设备:', deviceId);

	try {
		// 确保蓝牙适配器已初始化
		await openBluetoothAdapter();
	} catch (err) {
		console.error('[蓝牙工具] 蓝牙适配器初始化失败:', err);
		return {
			success: false,
			error: err as { errCode: number; errMsg: string },
		};
	}

	return new Promise((resolve) => {
		uni.createBLEConnection({
			deviceId: deviceId,
			success: () => {
				console.log('[蓝牙工具] 连接成功:', deviceId);

				// 设置MTU为最大支持值（512字节）
				setBLEMTU(deviceId, 512)
					.then(() => {
						console.log('[蓝牙工具] MTU设置成功');
					})
					.catch((err) => {
						console.warn('[蓝牙工具] MTU设置失败:', err);
					});

				resolve({ success: true });
			},
			fail: (err) => {
				console.error('[蓝牙工具] 连接失败:', err);

				if (err.errCode === 10008) {
					uni.showToast({
						title: '设备未找到',
						icon: 'none',
					});
				}
				resolve({ success: false, error: err });
			},
		});
	});
};

// 设置蓝牙MTU
const setBLEMTU = (deviceId: string, mtu: number): Promise<void> => {
	console.log('[蓝牙工具] 设置MTU:', deviceId, mtu);

	return new Promise((resolve) => {
		uni.setBLEMTU({
			deviceId: deviceId,
			mtu: mtu,
			success: () => {
				console.log('[蓝牙工具] MTU设置成功:', mtu);
				resolve();
			},
			fail: (err) => {
				// 忽略MTU设置失败，因为蓝牙栈会自动进行MTU协商
				console.warn('[蓝牙工具] MTU设置失败(蓝牙栈会自动协商):', err.errMsg);
				resolve(); // 即使失败也继续，不影响后续操作
			},
		});
	});
};

export const disconnectDevice = (deviceId: string): Promise<void> => {
	console.log('[蓝牙工具] 尝试断开连接:', deviceId);

	return new Promise((resolve) => {
		uni.closeBLEConnection({
			deviceId: deviceId,
			success: () => {
				console.log('[蓝牙工具] 断开连接成功:', deviceId);
				resolve();
			},
			fail: () => {
				console.log('[蓝牙工具] 断开连接失败:', deviceId);
				resolve();
			},
		});
	});
};

// GATT服务和特征UUID（与ESP32端一致）
const SERVICE_UUID_SHORT = 'ffe0';
const CHARACTERISTIC_UUID_SHORT = 'ffe1';

// 用于存储找到的服务和特征UUID
let discoveredServiceUuid = '';
let discoveredCharacteristicUuid = '';

export const getBLEServices = (deviceId: string): Promise<any[]> => {
	console.log('[蓝牙工具] 获取设备服务:', deviceId);

	return new Promise((resolve, reject) => {
		uni.getBLEDeviceServices({
			deviceId: deviceId,
			success: (res) => {
				console.log('[蓝牙工具] 获取服务成功:', res.services);
				resolve(res.services);
			},
			fail: (err) => {
				console.error('[蓝牙工具] 获取服务失败:', err);
				reject(err);
			},
		});
	});
};

export const getBLECharacteristics = (
	deviceId: string,
	serviceId: string,
): Promise<any[]> => {
	console.log('[蓝牙工具] 获取特征:', deviceId, serviceId);

	return new Promise((resolve, reject) => {
		uni.getBLEDeviceCharacteristics({
			deviceId: deviceId,
			serviceId: serviceId,
			success: (res) => {
				console.log('[蓝牙工具] 获取特征成功:', res.characteristics);
				resolve(res.characteristics);
			},
			fail: (err) => {
				console.error('[蓝牙工具] 获取特征失败:', err);
				reject(err);
			},
		});
	});
};

// 将短UUID转换为完整UUID格式
const formatUuid = (shortUuid: string): string => {
	return `0000${shortUuid}-0000-1000-8000-00805f9b34fb`;
};

// 生成请求消息
export const createRequestMessage = (
	id: number,
	msg: string | any[],
): string => {
	const request: RequestMessage = {
		seq: Date.now(),
		id,
		msg,
	};
	return JSON.stringify(request);
};

// 解析响应消息
export const parseResponseMessage = (data: string): ResponseMessage | null => {
	try {
		const parsed = JSON.parse(data) as ResponseMessage;
		console.log('[蓝牙工具] 解析响应消息:', parsed);
		return parsed;
	} catch {
		console.error('[蓝牙工具] 解析响应消息失败:', data);
		return null;
	}
};

// 检查UUID是否匹配
const matchesUuid = (uuid: string, targetShortUuid: string): boolean => {
	const normalizedUuid = uuid.toLowerCase().replace(/-/g, '');
	const targetFull = formatUuid(targetShortUuid)
		.toLowerCase()
		.replace(/-/g, '');

	// 支持：完整匹配、短UUID匹配、包含匹配
	return (
		normalizedUuid === targetShortUuid.toLowerCase() ||
		normalizedUuid === targetFull ||
		normalizedUuid.endsWith(targetShortUuid.toLowerCase())
	);
};

// 发现服务和特征
export const discoverServicesAndCharacteristics = async (
	deviceId: string,
): Promise<boolean> => {
	console.log('[蓝牙工具] 开始发现服务和特征:', deviceId);

	try {
		const services = await getBLEServices(deviceId);

		// 打印所有服务供调试
		console.log('[蓝牙工具] 所有服务:');
		services.forEach((service: any, index: number) => {
			console.log(
				`  服务${index + 1}: uuid=${service.uuid}, isPrimary=${service.isPrimary}`,
			);
		});

		// 查找目标服务 - 使用更灵活的匹配
		const targetService = services.find((service: any) => {
			return matchesUuid(service.uuid, SERVICE_UUID_SHORT);
		});

		if (!targetService) {
			console.error('[蓝牙工具] 未找到目标服务:', SERVICE_UUID_SHORT);
			return false;
		}

		discoveredServiceUuid = targetService.uuid;
		console.log('[蓝牙工具] 找到服务:', discoveredServiceUuid);

		// 获取该服务下的特征
		const characteristics = await getBLECharacteristics(
			deviceId,
			discoveredServiceUuid,
		);

		// 打印所有特征供调试
		console.log('[蓝牙工具] 服务', discoveredServiceUuid, '下的特征:');
		characteristics.forEach((char: any, index: number) => {
			console.log(
				`  特征${index + 1}: uuid=${char.uuid}, properties=${char.properties}`,
			);
		});

		// 查找目标特征 - 使用更灵活的匹配
		const targetCharacteristic = characteristics.find((char: any) => {
			return matchesUuid(char.uuid, CHARACTERISTIC_UUID_SHORT);
		});

		if (!targetCharacteristic) {
			console.error('[蓝牙工具] 未找到目标特征:', CHARACTERISTIC_UUID_SHORT);
			return false;
		}

		discoveredCharacteristicUuid = targetCharacteristic.uuid;
		console.log('[蓝牙工具] 找到特征:', discoveredCharacteristicUuid);

		return true;
	} catch (err) {
		console.error('[蓝牙工具] 发现服务和特征失败:', err);
		return false;
	}
};

export const sendCommand = async (
	deviceId: string,
	command: string,
): Promise<{ success: boolean; error?: any }> => {
	console.log('[蓝牙工具] 发送指令开始 ===================');
	console.log('[蓝牙工具] 设备ID:', deviceId);
	console.log('[蓝牙工具] 原始指令:', command);
	console.log('[蓝牙工具] 指令长度:', command.length);

	try {
		// 检查设备ID
		if (!deviceId) {
			console.error('[蓝牙工具] 设备ID为空');
			return { success: false, error: { errMsg: '设备ID为空' } };
		}

		// 如果还没有发现服务和特征，先进行发现
		if (!discoveredServiceUuid || !discoveredCharacteristicUuid) {
			console.log('[蓝牙工具] 未发现服务和特征，开始发现...');
			const success = await discoverServicesAndCharacteristics(deviceId);
			if (!success) {
				return { success: false, error: { errMsg: '未找到目标服务或特征' } };
			}
		}

		console.log(
			'[蓝牙工具] 使用服务:',
			discoveredServiceUuid,
			'特征:',
			discoveredCharacteristicUuid,
		);

		// 转换字符串为ArrayBuffer
		const buffer = stringToArrayBuffer(command);
		console.log('[蓝牙工具] 转换后的buffer长度:', buffer.byteLength);

		console.log('[蓝牙工具] 准备调用 writeBLECharacteristicValue...');
		await new Promise<void>((resolve, reject) => {
			uni.writeBLECharacteristicValue({
				deviceId: deviceId,
				serviceId: discoveredServiceUuid,
				characteristicId: discoveredCharacteristicUuid,
				value: buffer,
				success: () => {
					console.log('[蓝牙工具] writeBLECharacteristicValue 成功');
					resolve();
				},
				fail: (err: any) => {
					console.error('[蓝牙工具] writeBLECharacteristicValue 失败:', err);
					reject(new Error(`发送失败: ${err.errMsg || '未知错误'}`));
				},
			});
		});

		console.log('[蓝牙工具] 发送指令完成 ===================');
		return { success: true };
	} catch (err: any) {
		console.error('[蓝牙工具] 发送指令异常:', err);
		return { success: false, error: { errMsg: err.message || '发送异常' } };
	}
};

// 存储当前的回调函数
let currentCallback: ((data: string) => void) | null = null;

export const enableNotify = async (
	deviceId: string,
	callback: (data: string) => void,
): Promise<void> => {
	console.log('[蓝牙工具] 开启数据监听:', deviceId);

	try {
		// 如果还没有发现服务和特征，先进行发现
		if (!discoveredServiceUuid || !discoveredCharacteristicUuid) {
			const success = await discoverServicesAndCharacteristics(deviceId);
			if (!success) {
				throw new Error('未找到目标服务或特征');
			}
		}

		// 保存当前回调
		currentCallback = callback;

		return new Promise((resolve, reject) => {
			uni.notifyBLECharacteristicValueChange({
				deviceId: deviceId,
				serviceId: discoveredServiceUuid,
				characteristicId: discoveredCharacteristicUuid,
				state: true,
				success: () => {
					console.log('[蓝牙工具] 监听开启成功');
					resolve();
				},
				fail: (err) => {
					console.error('[蓝牙工具] 监听开启失败:', err);
					reject(err);
				},
			});
		});
	} catch (err) {
		console.error('[蓝牙工具] 开启监听异常:', err);
		throw err;
	}
};

// 全局数据接收处理函数（只注册一次）
uni.onBLECharacteristicValueChange((res) => {
	console.log('[蓝牙工具] 收到数据:', res);
	// res.value 实际上是 ArrayBuffer，需要类型断言
	const data = arrayBufferToString(res.value as unknown as ArrayBuffer);
	console.log('[蓝牙工具] 解析后数据:', data);

	// 调用当前回调
	if (currentCallback) {
		try {
			currentCallback(data);
		} catch (err) {
			console.error('[蓝牙工具] 回调执行失败:', err);
		}
	}
});

export const disableNotify = (deviceId: string): Promise<void> => {
	console.log('[蓝牙工具] 关闭数据监听:', deviceId);

	return new Promise((resolve, reject) => {
		uni.notifyBLECharacteristicValueChange({
			deviceId: deviceId,
			serviceId: discoveredServiceUuid || formatUuid(SERVICE_UUID_SHORT),
			characteristicId:
				discoveredCharacteristicUuid || formatUuid(CHARACTERISTIC_UUID_SHORT),
			state: false,
			success: () => {
				console.log('[蓝牙工具] 监听关闭成功');
				// 重置发现的UUID，下次连接时重新发现
				discoveredServiceUuid = '';
				discoveredCharacteristicUuid = '';
				// 清除回调函数
				currentCallback = null;
				resolve();
			},
			fail: (err) => {
				console.error('[蓝牙工具] 监听关闭失败:', err);
				reject(err);
			},
		});
	});
};

export const getConnectedDeviceId = async (): Promise<string | null> => {
	console.log('[蓝牙工具] 获取已连接设备ID');

	try {
		const devices = await getConnectedDevices();
		if (devices.length > 0) {
			return devices[0].deviceId;
		}
		return null;
	} catch (err) {
		console.error('[蓝牙工具] 获取已连接设备ID失败:', err);
		return null;
	}
};
