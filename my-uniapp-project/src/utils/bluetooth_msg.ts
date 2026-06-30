// 消息ID常量定义
export const MSG_ID_ECHO_REQUEST = 1; // echo请求
export const MSG_ID_ECHO_RESPONSE = 2; // echo响应
export const MSG_ID_WIFI_SCAN_REQUEST = 3; // WiFi扫描请求
export const MSG_ID_WIFI_SCAN_RESPONSE = 4; // WiFi扫描响应
export const MSG_ID_WIFI_CONNECT_REQUEST = 5; // WiFi连接请求
export const MSG_ID_WIFI_CONNECT_RESPONSE = 6; // WiFi连接响应
export const MSG_ID_WIFI_STATUS_REQUEST = 7; // WiFi状态查询请求
export const MSG_ID_WIFI_STATUS_RESPONSE = 8; // WiFi状态查询响应

// JSON消息协议定义
export interface RequestMessage {
	seq: number; // 序号，值为当前时间戳
	id: number; // 消息ID，区分不同的消息类型
	msg: string | any[]; // 消息体，字符串或字节数组
}

export interface ResponseMessage {
	ack: number; // 对应发送方的seq，必须包含
	id: number; // 响应消息ID（请求ID+1），必须包含
	err?: string; // 错误码，错误时包含，正确时不包含
	msg?: string | any[] | { [key: string]: any }; // 响应消息体，正确时包含（所有返回数据填充在此字段中），错误时不包含
}

// WiFi扫描响应消息结构
export interface WifiScanResponse {
	networks: Array<{ ssid: string; rssi: number }>;
	total: number;
	has_more: boolean;
}

// WiFi状态响应消息结构
export interface WifiStatusResponse {
	status?: string;
	ssid?: string;
	ip?: string;
	rssi?: number;
	failed_reason?: string;
}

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
