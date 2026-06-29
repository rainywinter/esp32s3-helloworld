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
				<view class="input-group">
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
				<button class="cancel-btn" @click="handleCancel">取消</button>
				<button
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
	emit('close');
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
}

.ssid-info {
	font-size: 28rpx;
	color: #666;
	margin-bottom: 30rpx;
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
