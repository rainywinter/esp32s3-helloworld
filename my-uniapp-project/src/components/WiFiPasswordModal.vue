<template>
	<view v-if="visible" class="modal-overlay" @click="handleOverlayClick">
		<view class="modal-content" @click.stop>
			<view class="modal-header">
				<text class="modal-title">连接WiFi</text>
			</view>
			<view class="modal-body">
				<view class="ssid-info">
					<text>网络名称: {{ ssid }}</text>
				</view>

				<!-- 连接状态显示 -->
				<view v-if="connecting" class="connecting-status">
					<view class="loading-spinner"></view>
					<text class="status-text">{{ connectStatusText }}</text>
				</view>

				<!-- 连接结果显示 -->
				<view
					v-if="connectResult"
					class="connect-result"
					:class="connectSuccess ? 'success' : 'error'"
				>
					<text class="result-icon">{{ connectSuccess ? '✓' : '✗' }}</text>
					<text class="result-text">{{ connectResult }}</text>
				</view>

				<view v-if="!connecting && !connectResult" class="input-group">
					<text class="input-label">WiFi密码</text>
					<input
						class="password-input"
						v-model="password"
						type="password"
						placeholder="请输入密码（至少8位）"
						@input="handleInput"
					/>
					<view class="password-hint">
						<text
							:class="{ error: password.length > 0 && password.length < 8 }"
						>
							{{ password.length }} / 8 位
						</text>
					</view>
				</view>
			</view>
			<view class="modal-footer">
				<button
					v-if="!connecting || connectResult"
					class="cancel-btn"
					@click="handleCancel"
				>
					{{ connectResult ? '关闭' : '取消' }}
				</button>
				<button
					v-if="!connecting && !connectResult"
					class="confirm-btn"
					:class="{ disabled: !canConfirm }"
					:disabled="!canConfirm"
					@click="handleConfirm"
				>
					确定
				</button>
			</view>
		</view>
	</view>
</template>

<script setup lang="ts">
import { ref, computed } from 'vue';

const props = defineProps<{
	visible: boolean;
	ssid: string;
	connecting?: boolean;
	connectResult?: string;
	connectSuccess?: boolean;
	connectStatusText?: string;
}>();

const emit = defineEmits<{
	close: [];
	confirm: [password: string];
}>();

const password = ref('');

const canConfirm = computed(() => {
	return password.value.length >= 8;
});

const handleInput = () => {
	console.log('[WiFi密码弹窗] 密码输入:', password.value);
};

const handleOverlayClick = () => {
	if (!props.connecting) {
		emit('close');
	}
};

const handleCancel = () => {
	password.value = '';
	emit('close');
};

const handleConfirm = () => {
	if (canConfirm.value) {
		emit('confirm', password.value);
		password.value = '';
	}
};
</script>

<style lang="scss" scoped>
.modal-overlay {
	position: fixed;
	top: 0;
	left: 0;
	right: 0;
	bottom: 0;
	background-color: rgba(0, 0, 0, 0.5);
	display: flex;
	align-items: center;
	justify-content: center;
	z-index: 1000;
}

.modal-content {
	width: 600rpx;
	background-color: #fff;
	border-radius: 20rpx;
	overflow: hidden;
}

.modal-header {
	padding: 30rpx;
	border-bottom: 1rpx solid #eee;
}

.modal-title {
	font-size: 32rpx;
	font-weight: 600;
	color: #333;
}

.modal-body {
	padding: 30rpx;
	min-height: 200rpx;
}

.ssid-info {
	font-size: 28rpx;
	color: #666;
	margin-bottom: 30rpx;
}

/* 连接状态显示 */
.connecting-status {
	display: flex;
	flex-direction: column;
	align-items: center;
	justify-content: center;
	padding: 40rpx 0;
}

.loading-spinner {
	width: 60rpx;
	height: 60rpx;
	border: 4rpx solid #f0f0f0;
	border-top-color: #007aff;
	border-radius: 50%;
	animation: spin 1s linear infinite;
	margin-bottom: 20rpx;
}

@keyframes spin {
	to {
		transform: rotate(360deg);
	}
}

.status-text {
	font-size: 28rpx;
	color: #666;
}

/* 连接结果显示 */
.connect-result {
	display: flex;
	flex-direction: column;
	align-items: center;
	justify-content: center;
	padding: 40rpx 0;

	&.success {
		.result-icon {
			color: #4cd964;
		}
		.result-text {
			color: #4cd964;
		}
	}

	&.error {
		.result-icon {
			color: #ff5252;
		}
		.result-text {
			color: #ff5252;
		}
	}
}

.result-icon {
	font-size: 80rpx;
	font-weight: bold;
	margin-bottom: 15rpx;
}

.result-text {
	font-size: 28rpx;
	text-align: center;
}

.input-group {
	display: flex;
	flex-direction: column;
}

.input-label {
	font-size: 26rpx;
	color: #666;
	margin-bottom: 15rpx;
}

.password-input {
	height: 80rpx;
	padding: 0 20rpx;
	border: 2rpx solid #eee;
	border-radius: 10rpx;
	font-size: 28rpx;
	background-color: #f9f9f9;
}

.password-hint {
	margin-top: 10rpx;
	font-size: 24rpx;
	text-align: right;

	.error {
		color: #ff5252;
	}
}

.modal-footer {
	display: flex;
	border-top: 1rpx solid #eee;
}

.cancel-btn {
	flex: 1;
	height: 88rpx;
	background-color: #f5f5f5;
	color: #666;
	font-size: 30rpx;
	border: none;
	border-radius: 0;
}

.confirm-btn {
	flex: 1;
	height: 88rpx;
	background-color: #007aff;
	color: #fff;
	font-size: 30rpx;
	border: none;
	border-radius: 0;

	&.disabled {
		background-color: #ccc;
		color: #999;
	}
}
</style>
