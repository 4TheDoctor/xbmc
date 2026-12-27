"""PKCS#7 padding with PyCryptodome's names."""


def pad(data_to_pad, block_size, style="pkcs7"):
    if style != "pkcs7":
        raise ValueError("Unsupported padding style: %s" % style)
    count = block_size - len(data_to_pad) % block_size
    return bytes(data_to_pad) + bytes([count]) * count


def unpad(padded_data, block_size, style="pkcs7"):
    if style != "pkcs7":
        raise ValueError("Unsupported padding style: %s" % style)
    data = bytes(padded_data)
    if not data or len(data) % block_size:
        raise ValueError("Input data is not padded")
    count = data[-1]
    if not 1 <= count <= block_size or data[-count:] != bytes([count]) * count:
        raise ValueError("Padding is incorrect.")
    return data[:-count]
