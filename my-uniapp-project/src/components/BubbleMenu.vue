<template>
	<view v-if="visible" class="bubble-menu" :style="menuStyle">
		<view class="menu-item" @click="handleRemove">
			<text>移除</text>
		</view>
	</view>
</template>

<script setup lang="ts">
import { computed } from 'vue';

const props = defineProps<{
	visible: boolean;
	position: { x: number; y: number };
}>();

const emit = defineEmits<{
	remove: [];
}>();

const menuStyle = computed(() => ({
	left: `${props.position.x}px`,
	top: `${props.position.y}px`,
}));

const handleRemove = () => {
	emit('remove');
};
</script>

<style lang="scss" scoped>
.bubble-menu {
	position: fixed;
	background-color: #fff;
	border-radius: 12rpx;
	box-shadow: 0 8rpx 24rpx rgba(0, 0, 0, 0.15);
	padding: 10rpx 0;
	min-width: 160rpx;
	display: flex;
	flex-direction: column;
	z-index: 9999;
}

.menu-item {
	padding: 20rpx 30rpx;
	font-size: 28rpx;
	color: #333;
	text-align: center;

	&:active {
		background-color: #f5f5f5;
	}
}
</style>
