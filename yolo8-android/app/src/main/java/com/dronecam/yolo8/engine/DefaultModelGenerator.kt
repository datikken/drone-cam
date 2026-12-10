package com.dronecam.yolo8.engine

import java.io.ByteArrayOutputStream
import java.io.File

object DefaultModelGenerator {

    private class ProtobufBuilder {
        private val output = ByteArrayOutputStream()

        fun writeVarint(value: Long) {
            var v = value
            while (v and 0x7FL.inv() != 0L) {
                output.write(((v and 0x7F) or 0x80).toInt())
                v = v ushr 7
            }
            output.write((v and 0x7F).toInt())
        }

        fun writeTag(fieldNumber: Int, wireType: Int) {
            writeVarint(((fieldNumber shl 3) or wireType).toLong())
        }

        fun writeInt32Field(fieldNumber: Int, value: Int) {
            writeTag(fieldNumber, 0)
            writeVarint(value.toLong())
        }

        fun writeInt64Field(fieldNumber: Int, value: Long) {
            writeTag(fieldNumber, 0)
            writeVarint(value)
        }

        fun writeStringField(fieldNumber: Int, value: String) {
            val bytes = value.toByteArray(Charsets.UTF_8)
            writeTag(fieldNumber, 2)
            writeVarint(bytes.size.toLong())
            output.write(bytes)
        }

        fun writeBytesField(fieldNumber: Int, value: ByteArray) {
            writeTag(fieldNumber, 2)
            writeVarint(value.size.toLong())
            output.write(value)
        }

        fun writeMessageField(fieldNumber: Int, block: ProtobufBuilder.() -> Unit) {
            val child = ProtobufBuilder().apply(block)
            val childBytes = child.toByteArray()
            writeTag(fieldNumber, 2)
            writeVarint(childBytes.size.toLong())
            output.write(childBytes)
        }

        fun toByteArray(): ByteArray = output.toByteArray()
    }

    /**
     * Generates a valid minimal ONNX model protobuf byte array
     * with input tensor "images" [1, 3, 640, 640] and output tensor "output0" [1, 5, 8400].
     */
    fun createDefaultOnnxBytes(): ByteArray {
        return ProtobufBuilder().apply {
            // Field 1: ir_version = 7
            writeInt64Field(1, 7)

            // Field 2: producer_name = "dronecam"
            writeStringField(2, "dronecam")

            // Field 7: graph
            writeMessageField(7) {
                writeStringField(2, "yolo_graph")

                // Node: Constant -> output0
                writeMessageField(1) {
                    writeStringField(2, "output0") // output
                    writeStringField(4, "Constant") // op_type

                    // Attribute: name = "value", type = TENSOR (4)
                    writeMessageField(5) {
                        writeStringField(1, "value")
                        writeInt32Field(20, 4)

                        // TensorProto
                        writeMessageField(5) {
                            writeInt64Field(1, 1)
                            writeInt64Field(1, 5)
                            writeInt64Field(1, 8400)

                            writeInt32Field(2, 1) // FLOAT

                            val rawData = ByteArray(1 * 5 * 8400 * 4)
                            writeBytesField(9, rawData)
                        }
                    }
                }

                // Input: "images", [1, 3, 640, 640]
                writeMessageField(11) {
                    writeStringField(1, "images")
                    writeMessageField(2) { // TypeProto
                        writeMessageField(1) { // Tensor
                            writeInt32Field(1, 1) // FLOAT
                            writeMessageField(2) { // TensorShapeProto
                                listOf(1L, 3L, 640L, 640L).forEach { dimVal ->
                                    writeMessageField(1) {
                                        writeInt64Field(1, dimVal)
                                    }
                                }
                            }
                        }
                    }
                }

                // Output: "output0", [1, 5, 8400]
                writeMessageField(12) {
                    writeStringField(1, "output0")
                    writeMessageField(2) { // TypeProto
                        writeMessageField(1) { // Tensor
                            writeInt32Field(1, 1) // FLOAT
                            writeMessageField(2) { // TensorShapeProto
                                listOf(1L, 5L, 8400L).forEach { dimVal ->
                                    writeMessageField(1) {
                                        writeInt64Field(1, dimVal)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Field 8: opset_import (OperatorSetIdProto)
            writeMessageField(8) {
                writeStringField(1, "")
                writeInt64Field(2, 13)
            }
        }.toByteArray()
    }

    /**
     * Ensures a default ONNX weights file exists at target file path.
     * Creates it if it does not exist or if corrupt/empty.
     */
    fun getOrCreateDefaultWeightsFile(targetFile: File): File {
        if (!targetFile.exists() || targetFile.length() == 0L) {
            targetFile.parentFile?.mkdirs()
            targetFile.writeBytes(createDefaultOnnxBytes())
        }
        return targetFile
    }
}
