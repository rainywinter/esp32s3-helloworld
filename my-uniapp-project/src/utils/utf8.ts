// UTF-8编码：字符串转字节数组（支持完整Unicode，包括Emoji等超出BMP的字符）
export const utf8Encode = (str: string): number[] => {
	const bytes: number[] = [];
	for (let i = 0; i < str.length; i++) {
		let charCode = str.charCodeAt(i);

		// 检测UTF-16代理对（用于编码超出BMP的字符）
		if (charCode >= 0xd800 && charCode <= 0xdbff && i + 1 < str.length) {
			const lowSurrogate = str.charCodeAt(i + 1);
			if (lowSurrogate >= 0xdc00 && lowSurrogate <= 0xdfff) {
				// 计算实际的Unicode码位
				const codePoint =
					0x10000 + ((charCode - 0xd800) << 10) + (lowSurrogate - 0xdc00);
				// 编码为4字节UTF-8
				bytes.push(0xf0 | ((codePoint >> 18) & 0x07));
				bytes.push(0x80 | ((codePoint >> 12) & 0x3f));
				bytes.push(0x80 | ((codePoint >> 6) & 0x3f));
				bytes.push(0x80 | (codePoint & 0x3f));
				i++; // 跳过低代理
				continue;
			}
		}

		// 普通字符编码
		if (charCode < 0x80) {
			bytes.push(charCode);
		} else if (charCode < 0x800) {
			bytes.push(0xc0 | (charCode >> 6));
			bytes.push(0x80 | (charCode & 0x3f));
		} else if (charCode < 0x10000) {
			bytes.push(0xe0 | (charCode >> 12));
			bytes.push(0x80 | ((charCode >> 6) & 0x3f));
			bytes.push(0x80 | (charCode & 0x3f));
		}
	}
	return bytes;
};

// UTF-8解码：字节数组转字符串（支持完整Unicode，包括Emoji等超出BMP的字符）
export const utf8Decode = (bytes: number[]): string => {
	let str = '';
	let i = 0;
	while (i < bytes.length) {
		let codePoint: number;
		if (bytes[i] < 0x80) {
			codePoint = bytes[i];
			i++;
		} else if (bytes[i] < 0xe0) {
			codePoint = ((bytes[i] & 0x1f) << 6) | (bytes[i + 1] & 0x3f);
			i += 2;
		} else if (bytes[i] < 0xf0) {
			codePoint =
				((bytes[i] & 0x0f) << 12) |
				((bytes[i + 1] & 0x3f) << 6) |
				(bytes[i + 2] & 0x3f);
			i += 3;
		} else {
			// 4字节UTF-8，用于编码超出BMP的字符
			codePoint =
				((bytes[i] & 0x07) << 18) |
				((bytes[i + 1] & 0x3f) << 12) |
				((bytes[i + 2] & 0x3f) << 6) |
				(bytes[i + 3] & 0x3f);
			i += 4;
		}

		// 处理超出BMP的字符（需要转换为UTF-16代理对）
		if (codePoint > 0xffff) {
			codePoint -= 0x10000;
			const highSurrogate = 0xd800 | (codePoint >> 10);
			const lowSurrogate = 0xdc00 | (codePoint & 0x3ff);
			str += String.fromCharCode(highSurrogate, lowSurrogate);
		} else {
			str += String.fromCharCode(codePoint);
		}
	}
	return str;
};

// ArrayBuffer转字符串
export const arrayBufferToString = (buffer: ArrayBuffer): string => {
	const view = new Uint8Array(buffer);
	const bytes = Array.from(view);
	return utf8Decode(bytes);
};

// 字符串转ArrayBuffer
export const stringToArrayBuffer = (str: string): ArrayBuffer => {
	const bytes = utf8Encode(str);
	const buffer = new ArrayBuffer(bytes.length);
	const view = new Uint8Array(buffer);
	for (let i = 0; i < bytes.length; i++) {
		view[i] = bytes[i];
	}
	return buffer;
};
